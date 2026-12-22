package fr.simplecpp.sle

import com.intellij.psi.PsiElement
import com.intellij.psi.PsiFile
import com.intellij.psi.PsiManager
import com.intellij.psi.tree.IElementType
import com.intellij.psi.util.CachedValueProvider
import com.intellij.psi.util.CachedValuesManager
import com.intellij.psi.util.PsiModificationTracker
import com.intellij.psi.util.PsiTreeUtil
import fr.simplecpp.sle.psi.*

// --- Accessors of the PSI tree ------------------------------------------------------------------

/** First child token of type [type], or null. */
fun PsiElement.token(type: IElementType): PsiElement? = node.findChildByType(type)?.psi

/** Text of the first child token of type [type], or null. */
fun PsiElement.tokenText(type: IElementType): String? = node.findChildByType(type)?.text

val SleNode.typeText: String? get() = tokenText(SleTypes.TYPE_NAME)
val SleNode.nodeIdText: String? get() = nodeId?.text
val SleNodeRef.typeText: String? get() = tokenText(SleTypes.TYPE_NAME)
val SleNodeRef.nodeIdText: String? get() = nodeId.text

/** Name of a style: `style accent` or `style Label`. */
val SleStyleDefinition.styleName: String? get() = tokenText(SleTypes.NAME) ?: tokenText(SleTypes.TYPE_NAME)
val SleStyleDefinition.isTypeStyle: Boolean get() = token(SleTypes.TYPE_NAME) != null

val SleComponentDefinition.componentName: String? get() = tokenText(SleTypes.TYPE_NAME)

/** Root node of a component: its body contains exactly one. */
val SleComponentDefinition.rootNode: SleNode? get() = block?.let { PsiTreeUtil.getChildOfType(it, SleNode::class.java) }

val SleParam.isEvent: Boolean get() = token(SleTypes.EVENT) != null

/** Name of a parameter, without `$`, or name of an event parameter. */
val SleParam.parameterName: String?
    get() = tokenText(SleTypes.VARIABLE)?.removePrefix("$") ?: tokenText(SleTypes.NAME)

val SleProperty.propertyName: String get() = firstChild.text
val SleStateBlock.stateName: String? get() = tokenText(SleTypes.NAME)
val SleHandler.eventName: String? get() = tokenText(SleTypes.NAME)
val SleDeclaration.variableName: String get() = firstChild.text

val SleImportStatement.path: String? get() = tokenText(SleTypes.STRING)?.removeSurrounding("\"")

/** Path of `image("logo.png")`. */
val SleImageFile.path: String? get() = tokenText(SleTypes.STRING)?.removeSurrounding("\"")

// --- Symbols of the file and of its imports -----------------------------------------------------

/** Component written in a file: parameters, events and type of its root. */
class ComponentInfo(val definition: SleComponentDefinition) {
    val name: String = definition.componentName.orEmpty()
    val parameters: List<String> = definition.paramList.filter { !it.isEvent }.mapNotNull { it.parameterName }
    val events: List<String> = definition.paramList.filter { it.isEvent }.mapNotNull { it.parameterName }
    val rootType: String? get() = definition.rootNode?.typeText
}

/**
 * Symbols known in a file: those of the file and of the files it imports, searched next to the
 * file. The engine also searches the memory tree and the import folders of the host, which the
 * editor does not know: [allImportsFound] says if the symbols are complete.
 */
class SleSymbols {
    /** Variables of the file level, here and in the imported files. */
    val variables = linkedMapOf<String, PsiElement>()

    /** Inner declarations, loop variables and parameters: names offered by the completion. */
    val localVariables = linkedSetOf<String>()
    val styles = linkedMapOf<String, SleStyleDefinition>()
    val components = linkedMapOf<String, ComponentInfo>()
    val fileNodes = linkedMapOf<String, SleNode>()
    val actions = linkedSetOf<String>()
    val icons = linkedSetOf<String>()

    /** Names of images of the host written in the files. */
    val images = linkedSetOf<String>()
    val fontFamilies = linkedSetOf<String>()
    val hostTypes = linkedSetOf<String>()
    val files = mutableListOf<SleFile>()
    var allImportsFound = true
        private set

    /** Named styles, without the type styles. */
    val namedStyles: List<String> get() = styles.values.filter { !it.isTypeStyle }.mapNotNull { it.styleName }

    companion object {
        /** Symbols of [file], cached until the next change of a file of the project. */
        fun of(file: PsiFile): SleSymbols {
            val original = file.originalFile
            if (original != file) {
                return collect(file)
            }

            return CachedValuesManager.getCachedValue(original) {
                CachedValueProvider.Result.create(collect(original), PsiModificationTracker.MODIFICATION_COUNT)
            }
        }

        private fun collect(file: PsiFile): SleSymbols {
            val symbols = SleSymbols()
            if (file is SleFile) {
                symbols.collectFile(file, mutableSetOf())
            }

            return symbols
        }

        /** File imported by [import], next to the file that imports it, or null. */
        fun importedFile(import: SleImportStatement): SleFile? {
            val path = import.path ?: return null

            return fileNextTo(import, path) as? SleFile
        }

        /** File at [path], relative to the file that contains [element], or null. */
        fun fileNextTo(element: PsiElement, path: String): PsiFile? {
            val directory = element.containingFile.originalFile.virtualFile?.parent ?: return null
            val virtualFile = directory.findFileByRelativePath(path)?.takeIf { !it.isDirectory } ?: return null

            return PsiManager.getInstance(element.project).findFile(virtualFile)
        }
    }

    private fun collectFile(file: SleFile, visited: MutableSet<SleFile>) {
        if (!visited.add(file)) {
            return
        }
        files += file

        // File level: styles, components, variables and nodes that a NodeRef may reference
        for (child in file.children) {
            when (child) {
                is SleStyleDefinition -> child.styleName?.let { styles.putIfAbsent(it, child) }
                is SleComponentDefinition -> child.componentName?.let { components.putIfAbsent(it, ComponentInfo(child)) }
                is SleDeclaration -> variables.putIfAbsent(child.variableName, child)
                is SleNode -> child.nodeIdText?.let { fileNodes.putIfAbsent(it, child) }
            }
        }

        // Inner declarations, loop variables and parameters, for the completion
        PsiTreeUtil.findChildrenOfAnyType(file, SleDeclaration::class.java, SleForStatement::class.java, SleParam::class.java)
            .forEach { element ->
                element.node.getChildren(null)
                    .filter { it.elementType == SleTypes.VARIABLE }
                    .forEach { localVariables += it.text }
            }

        // Actions called, icons and font families written, types registered by the host
        PsiTreeUtil.findChildrenOfType(file, SleCall::class.java).forEach { call ->
            call.tokenText(SleTypes.NAME)?.let { actions += it }
        }
        PsiTreeUtil.findChildrenOfType(file, SleProperty::class.java).forEach { property ->
            val names = PsiTreeUtil.findChildrenOfType(property, SleSymbol::class.java).map { it.text }
            when (property.propertyName) {
                "icon" -> icons.addAll(names)
                "image", "background-image" -> images.addAll(names)
                "font", "font-name" -> fontFamilies.addAll(names.filter { it !in FONT_KEYWORDS })
            }
        }
        PsiTreeUtil.findChildrenOfType(file, SleNode::class.java).forEach { node ->
            node.typeText?.takeIf { it !in SleSchema.types }?.let { hostTypes += it }
        }

        // Imported files
        PsiTreeUtil.findChildrenOfType(file, SleImportStatement::class.java).forEach { import ->
            val imported = importedFile(import)
            if (imported == null) {
                allImportsFound = false
            } else {
                collectFile(imported, visited)
            }
        }
    }
}

private val FONT_KEYWORDS = setOf("regular", "bold", "normal", "italic")

// --- What a block applies to --------------------------------------------------------------------

/**
 * What the properties of a block apply to: a node of a type, a style (named or of a type), or the
 * body of a component, which only contains its root node.
 */
sealed class BlockOwner {
    data class Node(val typeName: String) : BlockOwner()
    data class NamedStyle(val name: String) : BlockOwner()
    data class TypeStyle(val typeName: String) : BlockOwner()
    data object ComponentBody : BlockOwner()
    data object File : BlockOwner()
}

/** What the members around [element] apply to: an `if`, a `for` or a state block is transparent. */
fun blockOwnerOf(element: PsiElement): BlockOwner {
    var current: PsiElement? = element.parent
    while (current != null) {
        when (current) {
            is SleNode -> return current.typeText?.let { BlockOwner.Node(it) } ?: BlockOwner.File
            is SleStyleDefinition -> {
                val name = current.styleName ?: return BlockOwner.File
                return if (current.isTypeStyle) BlockOwner.TypeStyle(name) else BlockOwner.NamedStyle(name)
            }
            is SleComponentDefinition -> return BlockOwner.ComponentBody
            is SleFile -> return BlockOwner.File
        }
        current = current.parent
    }

    return BlockOwner.File
}

/**
 * Properties, events and states of a type: builtin, component (its parameters and those of its
 * root), or registered by the host (unknown: [known] is false and nothing is checked).
 */
class TypeInfo(
    val known: Boolean,
    val properties: Map<String, PropertyDef>,
    val parameters: List<String> = emptyList(),
    val events: List<String> = emptyList(),
    val builtin: WidgetType? = null,
) {
    fun accepts(property: String) = !known || property in properties || property in parameters
    fun hasEvent(event: String) = !known || event in events

    companion object {
        val UNKNOWN = TypeInfo(false, SleSchema.allProperties)

        /** Information of the type [name], seen from [symbols]. */
        fun of(name: String, symbols: SleSymbols, visited: MutableSet<String> = mutableSetOf()): TypeInfo {
            // Builtin type
            SleSchema.types[name]?.let { type ->
                return TypeInfo(true, type.properties.associateBy { it.name }, events = type.events, builtin = type)
            }

            // Component: its parameters, then the properties and events of its root
            val component = symbols.components[name] ?: return UNKNOWN
            if (!visited.add(name)) {
                return UNKNOWN
            }
            val root = component.rootType?.let { of(it, symbols, visited) } ?: UNKNOWN

            return TypeInfo(
                known = root.known,
                properties = root.properties,
                parameters = component.parameters,
                events = component.events + root.events,
                builtin = root.builtin,
            )
        }
    }
}

/** Properties and events allowed by [owner]; null for a block that has none (component body, file). */
fun typeInfoOf(owner: BlockOwner, symbols: SleSymbols): TypeInfo? = when (owner) {
    is BlockOwner.Node -> TypeInfo.of(owner.typeName, symbols)
    is BlockOwner.TypeStyle -> SleSchema.types[owner.typeName]?.let { TypeInfo.of(it.name, symbols) } ?: TypeInfo.UNKNOWN
    is BlockOwner.NamedStyle -> TypeInfo.UNKNOWN
    BlockOwner.ComponentBody, BlockOwner.File -> null
}

/** Component that contains [element], or null. */
fun enclosingComponent(element: PsiElement): SleComponentDefinition? =
    PsiTreeUtil.getParentOfType(element, SleComponentDefinition::class.java)
