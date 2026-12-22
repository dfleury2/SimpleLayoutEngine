package fr.simplecpp.sle

import com.intellij.lang.annotation.AnnotationHolder
import com.intellij.lang.annotation.Annotator
import com.intellij.lang.annotation.HighlightSeverity
import com.intellij.openapi.editor.colors.TextAttributesKey
import com.intellij.openapi.util.TextRange
import com.intellij.psi.PsiElement
import com.intellij.psi.TokenType
import com.intellij.psi.util.PsiTreeUtil
import com.intellij.psi.util.elementType
import fr.simplecpp.sle.psi.*

/**
 * Semantic colors (property, state, event…), expressions interpolated in the strings, and the
 * checks the engine makes on loading that the editor can make alone (§ 4.2, 5, 8, 9, 12).
 *
 * The types registered by the host and the files it provides (memory tree, import folders) are
 * unknown to the editor: what depends on them is not checked.
 */
class SleAnnotator : Annotator {
    override fun annotate(element: PsiElement, holder: AnnotationHolder) {
        when (element) {
            is SleProperty -> checkProperty(element, holder)
            is SleStateBlock -> checkStateBlock(element, holder)
            is SleHandler -> checkHandler(element, holder)
            is SleTriggerCall -> checkTrigger(element, holder)
            is SleUseStatement -> checkUse(element, holder)
            is SleImportStatement -> checkImport(element, holder)
            is SleNodeRef -> checkNodeRef(element, holder)
            is SleStyleDefinition -> checkStyle(element, holder)
            is SleNodeId -> checkNodeId(element, holder)
            is SleColor -> checkColor(element, holder)
            is SleImageFile -> checkImageFile(element, holder)
            else -> colorLeaf(element, holder)
        }
    }

    // --- Colors ----------------------------------------------------------------------------------

    private fun colorLeaf(element: PsiElement, holder: AnnotationHolder) {
        val parent = element.parent
        val key = when (element.elementType) {
            SleTypes.NAME -> when (parent) {
                is SleProperty -> SleColors.PROPERTY
                is SleSymbol -> if (isInUse(parent)) SleColors.STYLE_NAME else SleColors.SYMBOL
                is SleStateBlock -> SleColors.STATE
                is SleHandler, is SleTriggerCall, is SleParam -> SleColors.EVENT
                is SleCall -> SleColors.ACTION
                is SleImageFile -> SleColors.COLOR_FUNCTION
                is SleStyleDefinition -> SleColors.STYLE_NAME
                else -> null
            }
            SleTypes.TYPE_NAME -> if (parent is SleStyleDefinition) SleColors.STYLE_NAME else null
            SleTypes.STRING -> {
                colorInterpolations(element, holder)
                null
            }
            else -> null
        } ?: return
        paint(holder, element.textRange, key)
    }

    private fun isInUse(element: PsiElement) = PsiTreeUtil.getParentOfType(element, SleUseStatement::class.java, false) != null

    /** Expressions `{…}` of a string: braces, then each token with the color of the code. */
    private fun colorInterpolations(literal: PsiElement, holder: AnnotationHolder) {
        val start = literal.textRange.startOffset
        val parts = stringParts(literal.text)

        // Lone braces
        parts.loneBraces.forEach { brace ->
            holder.newAnnotation(HighlightSeverity.ERROR, "Lone brace in a string: write {{ or }} for a literal brace")
                .range(brace.shiftRight(start))
                .create()
        }

        for (interpolation in parts.interpolations) {
            // Braces
            val range = interpolation.shiftRight(start)
            paint(holder, TextRange(range.startOffset, range.startOffset + 1), SleColors.INTERPOLATION)
            paint(holder, TextRange(range.endOffset - 1, range.endOffset), SleColors.INTERPOLATION)

            // Tokens of the expression, read as between parentheses; `\"` is a quote of the expression
            val expression = literal.text.substring(interpolation.startOffset + 1, interpolation.endOffset - 1).replace("\\\"", " \"")
            if (expression.isBlank()) {
                holder.newAnnotation(HighlightSeverity.ERROR, "Empty interpolation").range(range).create()
                continue
            }
            val lexer = SleLexer()
            lexer.start(expression, 0, expression.length, SleLexer.INSIDE_PARENTHESES_STATE)
            while (lexer.tokenType != null) {
                val type = lexer.tokenType
                val tokenRange = TextRange(lexer.tokenStart, lexer.tokenEnd).shiftRight(range.startOffset + 1)
                if (type == TokenType.BAD_CHARACTER) {
                    holder.newAnnotation(HighlightSeverity.ERROR, "Unexpected character").range(tokenRange).create()
                } else {
                    SleColors.ofToken(type)?.let { paint(holder, tokenRange, it) }
                }
                lexer.advance()
            }
        }
    }

    private fun paint(holder: AnnotationHolder, range: TextRange, key: TextAttributesKey) {
        holder.newSilentAnnotation(HighlightSeverity.INFORMATION).range(range).textAttributes(key).create()
    }

    private fun error(holder: AnnotationHolder, element: PsiElement, message: String) {
        holder.newAnnotation(HighlightSeverity.ERROR, message).range(element).create()
    }

    // --- Properties ------------------------------------------------------------------------------

    private fun checkProperty(property: SleProperty, holder: AnnotationHolder) {
        val name = property.propertyName
        val nameElement = property.firstChild

        // The same property twice in a block, even with a `use` or an `if` in between
        val previous = generateSequence(property.prevSibling) { it.prevSibling }
            .filterIsInstance<SleProperty>()
            .firstOrNull { it.propertyName == name }
        if (previous != null) {
            error(holder, nameElement, "Property '$name' already written in this block")
        }

        // Property accepted by the node, the type style or the component
        val owner = blockOwnerOf(property)
        val symbols = SleSymbols.of(property.containingFile)
        val info = typeInfoOf(owner, symbols) ?: return
        val inState = PsiTreeUtil.getParentOfType(property, SleStateBlock::class.java) != null
        if (inState && name in info.parameters) {
            error(holder, nameElement, "A parameter of a component cannot be written in a state block")
            return
        }
        if (inState && name == "enabled") {
            error(holder, nameElement, "'enabled' is not allowed in a state block")
            return
        }
        if (!info.accepts(name)) {
            error(holder, nameElement, "Unknown property '$name' for ${describe(owner, symbols)}")
            return
        }

        // Written symbols, against the kind of the property
        val definition = if (info.known) info.properties[name] else SleSchema.commonDefinition(name)
        if (name in info.parameters) {
            checkSeparators(property, null, holder)
        } else if (definition != null) {
            checkSeparators(property, definition, holder)
            checkImages(property, definition, holder)
            checkSymbols(property, definition, holder)
        }
    }

    /** `,` between two layers and `/` before a size: only in the backgrounds; [definition] is null for a parameter. */
    private fun checkSeparators(property: SleProperty, definition: PropertyDef?, holder: AnnotationHolder) {
        val name = property.propertyName
        if (definition?.hasLayers != true) {
            property.token(SleTypes.COMMA)?.let { error(holder, it, "$name: ',' not allowed here") }
        }
        if (definition?.kind != PropertyKind.BACKGROUND) {
            property.layerList.forEach { layer ->
                layer.token(SleTypes.DIV)?.let { error(holder, it, "$name: '/' not allowed here") }
            }
        }
    }

    /** `image("…")`: only in the properties that take an image, once per layer. */
    private fun checkImages(property: SleProperty, definition: PropertyDef, holder: AnnotationHolder) {
        val name = definition.name
        if (!definition.acceptsImage) {
            PsiTreeUtil.findChildrenOfType(property, SleImageFile::class.java).forEach {
                error(holder, it, "$name: image not allowed here")
            }
            return
        }

        property.layerList.forEach { layer ->
            val images = layer.exprList.filter { PsiTreeUtil.findChildOfType(it, SleImageFile::class.java) != null }
            images.drop(1).forEach { error(holder, it, "$name: a single image per layer, the others after a ','") }
        }
    }

    private fun describe(owner: BlockOwner, symbols: SleSymbols): String = when (owner) {
        is BlockOwner.Node -> {
            val component = symbols.components[owner.typeName]
            if (component != null) "component ${owner.typeName} (root ${component.rootType ?: "?"})" else owner.typeName
        }
        is BlockOwner.TypeStyle -> owner.typeName
        is BlockOwner.NamedStyle -> "style ${owner.name}"
        else -> "this block"
    }

    /** Layers of the shorthand `background`: colors, only in the last one, and sizes, only after a `/`. */
    private fun checkBackground(property: SleProperty, holder: AnnotationHolder) {
        val name = property.propertyName
        val layers = property.layerList
        for (layer in layers) {
            val slash = layer.token(SleTypes.DIV)
            val colors = mutableListOf<PsiElement>()
            for (value in layer.exprList) {
                val afterSlash = slash != null && value.textOffset > slash.textOffset
                colors += PsiTreeUtil.findChildrenOfType(value, SleColor::class.java).filter { it.parent !is SleColor }

                // Each symbol is a keyword of a part of the layer, otherwise a color of the engine
                for (symbol in PsiTreeUtil.findChildrenOfType(value, SleSymbol::class.java)) {
                    if (PsiTreeUtil.getParentOfType(symbol, SleColor::class.java) != null) {
                        continue
                    }
                    when (val text = symbol.text) {
                        in SleSchema.positions, in SleSchema.backgroundRepeats, in SleSchema.backgroundOrigins -> {}
                        in SleSchema.backgroundSizes -> if (!afterSlash) {
                            error(holder, symbol, "$name: a size is written after a position and a '/' (center / $text)")
                        }
                        in SleSchema.engineColors -> colors += symbol
                        else -> error(holder, symbol, "$name: invalid color '$text'")
                    }
                }
            }

            // Color at the back of all the images
            if (layer != layers.last()) {
                colors.forEach { error(holder, it, "$name: the color is only allowed in the last layer") }
            }

            // Position before the `/`, unless it depends on a variable or a condition
            val position = slash?.let { layer.exprList.lastOrNull { value -> value.textOffset < it.textOffset } } ?: continue
            val isImageOrColor = PsiTreeUtil.findChildOfAnyType(position, SleImageFile::class.java, SleColor::class.java) != null
            val isOtherKeyword = position.text in SleSchema.backgroundRepeats || position.text in SleSchema.backgroundOrigins
            if (isImageOrColor || isOtherKeyword) {
                error(holder, slash, "$name: a size after '/' follows a position (center / cover)")
            }
        }
    }

    /** Symbols of the values of [property]: keywords of an enumeration, colors of the engine, `auto`. */
    private fun checkSymbols(property: SleProperty, definition: PropertyDef, holder: AnnotationHolder) {
        if (definition.kind == PropertyKind.BACKGROUND) {
            checkBackground(property, holder)
            return
        }

        val values = property.layerList.flatMap { it.exprList }
        val name = definition.name
        for ((index, value) in values.withIndex()) {
            for (symbol in PsiTreeUtil.findChildrenOfType(value, SleSymbol::class.java)) {
                val text = symbol.text
                val message = when (definition.kind) {
                    PropertyKind.ENUM, PropertyKind.BACKGROUND_POSITION, PropertyKind.BACKGROUND_KEYWORDS -> if (text in definition.keywords) {
                        null
                    } else {
                        "$name: invalid value '$text' (expected: ${definition.keywords.joinToString(", ")})"
                    }
                    PropertyKind.COLOR -> if (text in SleSchema.engineColors) null else "$name: invalid color '$text'"
                    PropertyKind.BORDER -> when {
                        index == 0 -> "$name: invalid width '$text'"
                        text !in SleSchema.engineColors -> "$name: invalid color '$text'"
                        else -> null
                    }
                    PropertyKind.SIZE, PropertyKind.LENGTH -> if (text == "auto") null else "$name: invalid number '$text'"
                    PropertyKind.NUMBER, PropertyKind.FONT_SIZE -> "$name: invalid number '$text'"
                    else -> null
                }
                message?.let { error(holder, symbol, it) }
            }
        }
    }

    // --- States, handlers, trigger ---------------------------------------------------------------

    private fun checkStateBlock(block: SleStateBlock, holder: AnnotationHolder) {
        val nameElement = block.token(SleTypes.NAME) ?: return
        val state = nameElement.text
        if (state !in SleSchema.states) {
            error(holder, nameElement, "Unknown state ':$state' (expected: ${SleSchema.states.joinToString(", ") { ":$it" }})")
            return
        }

        // State supported by the type of the node, or of the style
        val owner = blockOwnerOf(block)
        val typeName = when (owner) {
            is BlockOwner.Node -> owner.typeName
            is BlockOwner.TypeStyle -> owner.typeName
            else -> return
        }
        val type = TypeInfo.of(typeName, SleSymbols.of(block.containingFile)).builtin ?: return
        if (!type.acceptsState(state)) {
            val accepted = if (type.states.isEmpty()) "none" else type.states.joinToString(", ") { ":$it" }
            error(holder, nameElement, "${type.name} has no state ':$state' (expected: $accepted)")
        }
    }

    private fun checkHandler(handler: SleHandler, holder: AnnotationHolder) {
        val nameElement = handler.token(SleTypes.NAME) ?: return
        val event = nameElement.text
        if (event.contains('-') && event !in SleSchema.eventRoles) {
            error(holder, nameElement, "The name of an event does not contain '-'")
        }

        // Event of the type of the node
        val owner = blockOwnerOf(handler) as? BlockOwner.Node ?: return
        val symbols = SleSymbols.of(handler.containingFile)
        val info = TypeInfo.of(owner.typeName, symbols)
        if (!info.hasEvent(event)) {
            val expected = if (info.events.isEmpty()) "none" else info.events.joinToString(", ")
            error(holder, nameElement, "Unknown event '$event' for ${describe(owner, symbols)} (expected: $expected)")
        }

        // Name of the action
        handler.call?.token(SleTypes.NAME)?.let { action ->
            if (action.text.contains('-')) {
                error(holder, action, "The name of an action does not contain '-'")
            }
        }
    }

    private fun checkTrigger(trigger: SleTriggerCall, holder: AnnotationHolder) {
        val nameElement = trigger.token(SleTypes.NAME) ?: return
        val component = enclosingComponent(trigger)
        if (component == null) {
            error(holder, trigger.firstChild, "'trigger' is only allowed in a component")
            return
        }

        // Event parameter of the component, with at most one value
        val events = ComponentInfo(component).events
        if (nameElement.text !in events) {
            error(holder, nameElement, "'${nameElement.text}' is not an event parameter of ${component.componentName}")
        }
        val arguments = trigger.arguments ?: return
        if (arguments.exprList.size > 1) {
            error(holder, arguments, "'trigger' passes at most one value")
        }
    }

    // --- Styles, imports, nodes ------------------------------------------------------------------

    private fun checkUse(use: SleUseStatement, holder: AnnotationHolder) {
        val symbols = SleSymbols.of(use.containingFile)
        if (!symbols.allImportsFound) {
            return
        }
        for (symbol in PsiTreeUtil.findChildrenOfType(use, SleSymbol::class.java)) {
            val style = symbols.styles[symbol.text]
            when {
                style == null -> error(holder, symbol, "Unknown style '${symbol.text}'")
                style.isTypeStyle -> error(holder, symbol, "'${symbol.text}' is a type style: it cannot be used")
            }
        }
    }

    private fun checkImport(import: SleImportStatement, holder: AnnotationHolder) {
        val pathElement = import.token(SleTypes.STRING) ?: return
        val path = import.path.orEmpty()
        if (isAbsolutePath(path)) {
            error(holder, pathElement, "An import path is relative")
            return
        }
        if (SleSymbols.importedFile(import) == null) {
            warnNotFound(path, pathElement, holder)
        }
    }

    /** File of `image("…")`: a relative path without interpolation; searched like an import. */
    private fun checkImageFile(image: SleImageFile, holder: AnnotationHolder) {
        val pathElement = image.token(SleTypes.STRING) ?: return
        val path = image.path.orEmpty()
        when {
            stringParts(pathElement.text).interpolations.isNotEmpty() ->
                error(holder, pathElement, "The path of an image has no interpolation: write the name of an image loaded by the host")
            isAbsolutePath(path) -> error(holder, pathElement, "An image path is relative")
            SleSymbols.fileNextTo(image, path) == null -> warnNotFound(path, pathElement, holder)
        }
    }

    private fun isAbsolutePath(path: String) = path.startsWith("/") || Regex("^[A-Za-z]:").containsMatchIn(path)

    private fun warnNotFound(path: String, pathElement: PsiElement, holder: AnnotationHolder) {
        holder.newAnnotation(
            HighlightSeverity.WEAK_WARNING,
            "'$path' not found next to this file: it must be in the memory tree or in an import folder of the host",
        ).range(pathElement).create()
    }

    private fun checkNodeRef(reference: SleNodeRef, holder: AnnotationHolder) {
        val symbols = SleSymbols.of(reference.containingFile)
        val id = reference.nodeIdText ?: return
        val definition = symbols.fileNodes[id]
        if (definition == null) {
            if (symbols.allImportsFound) {
                error(holder, reference.nodeId, "No node $id at file level, here or in the imported files")
            }
            return
        }
        if (definition.typeText != reference.typeText) {
            error(holder, reference, "$id is a ${definition.typeText}, not a ${reference.typeText}")
        }
    }

    private fun checkStyle(style: SleStyleDefinition, holder: AnnotationHolder) {
        val typeElement = style.token(SleTypes.TYPE_NAME) ?: return
        val name = typeElement.text
        when {
            name in SleSchema.types -> {}
            name in SleSymbols.of(style.containingFile).components ->
                error(holder, typeElement, "A component has no type style: write a named style (lowercase)")
            else -> holder.newAnnotation(HighlightSeverity.WARNING, "'$name' is not a builtin type: it must be registered by the host")
                .range(typeElement)
                .create()
        }
    }

    /** `#name` after a type: identifier `'#' [a-z_] [A-Za-z0-9_-]*`. */
    private fun checkNodeId(nodeId: SleNodeId, holder: AnnotationHolder) {
        paint(holder, nodeId.textRange, SleColors.NODE_ID)
        if (!NODE_ID.matches(nodeId.text)) {
            error(holder, nodeId, "A node identifier starts with a lowercase letter or '_'")
        }
    }

    /** `#…` in value position: exactly 6 or 8 hexadecimal digits. */
    private fun checkColor(color: SleColor, holder: AnnotationHolder) {
        val hash = color.token(SleTypes.HASH) ?: return
        if (!HEX_COLOR.matches(hash.text)) {
            error(holder, hash, "Invalid color: #rrggbb or #rrggbbaa expected")
        }
    }

    private companion object {
        val NODE_ID = Regex("#[a-z_][A-Za-z0-9_-]*")
        val HEX_COLOR = Regex("#([0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})")
    }
}
