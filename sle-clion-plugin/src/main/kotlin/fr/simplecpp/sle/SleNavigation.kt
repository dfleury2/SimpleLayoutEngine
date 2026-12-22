package fr.simplecpp.sle

import com.intellij.codeInsight.navigation.actions.GotoDeclarationHandler
import com.intellij.openapi.editor.Editor
import com.intellij.psi.PsiElement
import com.intellij.psi.util.PsiTreeUtil
import com.intellij.psi.util.elementType
import fr.simplecpp.sle.psi.*

/**
 * Ctrl+click / Ctrl+B: style of a `use`, component of an instance, definition of a NodeRef (and
 * back, from a definition to its NodeRef), declaration of a variable, parameter or event of a
 * component, imported file, file of an image.
 */
class SleGotoDeclarationHandler : GotoDeclarationHandler {
    override fun getGotoDeclarationTargets(sourceElement: PsiElement?, offset: Int, editor: Editor?): Array<PsiElement>? {
        val leaf = sourceElement ?: return null
        val targets = targetsOf(leaf)

        return if (targets.isEmpty()) null else targets.toTypedArray()
    }

    private fun targetsOf(leaf: PsiElement): List<PsiElement> {
        val parent = leaf.parent ?: return emptyList()
        val symbols = SleSymbols.of(leaf.containingFile)
        val text = leaf.text

        return when (leaf.elementType) {
            SleTypes.VARIABLE -> listOfNotNull(resolveVariable(leaf, symbols))

            // Style of a `use`
            SleTypes.NAME -> when {
                parent is SleSymbol && PsiTreeUtil.getParentOfType(parent, SleUseStatement::class.java) != null ->
                    listOfNotNull(symbols.styles[text])
                parent is SleProperty -> listOfNotNull(componentParameter(parent, text, event = false, symbols))
                parent is SleHandler -> listOfNotNull(componentParameter(parent, text, event = true, symbols))
                parent is SleTriggerCall -> enclosingComponent(parent)?.paramList?.filter {
                    it.isEvent && it.parameterName == text
                }.orEmpty()
                else -> emptyList()
            }

            // Component of an instance, or definition of a NodeRef
            SleTypes.TYPE_NAME -> when (parent) {
                is SleNodeRef -> listOfNotNull(symbols.fileNodes[parent.nodeIdText])
                is SleNode -> listOfNotNull(symbols.components[text]?.definition)
                else -> emptyList()
            }

            // Definition of a NodeRef, or NodeRef of a definition
            SleTypes.HASH -> when (val owner = parent.parent) {
                is SleNodeRef -> listOfNotNull(symbols.fileNodes[text])
                is SleNode -> nodeRefsTo(owner, symbols)
                else -> emptyList()
            }

            SleTypes.STRING -> when (parent) {
                is SleImportStatement -> listOfNotNull(SleSymbols.importedFile(parent))
                is SleImageFile -> listOfNotNull(parent.path?.let { SleSymbols.fileNextTo(parent, it) })
                else -> emptyList()
            }

            else -> emptyList()
        }
    }

    /** Parameter of the component instantiated by the node around [element], or null. */
    private fun componentParameter(element: PsiElement, name: String, event: Boolean, symbols: SleSymbols): PsiElement? {
        val owner = blockOwnerOf(element) as? BlockOwner.Node ?: return null
        val component = symbols.components[owner.typeName] ?: return null

        return component.definition.paramList.firstOrNull { it.isEvent == event && it.parameterName == name }
    }

    /** NodeRefs to the file-level node [node], in the files known from this one. */
    private fun nodeRefsTo(node: SleNode, symbols: SleSymbols): List<PsiElement> {
        if (node.parent !is SleFile) {
            return emptyList()
        }

        return symbols.files.flatMap { file ->
            PsiTreeUtil.findChildrenOfType(file, SleNodeRef::class.java).filter { it.nodeIdText == node.nodeIdText }
        }
    }
}

/**
 * Declaration read by the variable [leaf] (§ 5.9, 5.10): the last declaration written above it in
 * its block or in an enclosing block (`if` has no scope), a loop variable, a parameter of the
 * component, then the file level of the loaded files.
 */
fun resolveVariable(leaf: PsiElement, symbols: SleSymbols): PsiElement? {
    val name = leaf.text

    // The declared variable itself
    val declaration = leaf.parent as? SleDeclaration
    if (declaration != null && declaration.firstChild == leaf) {
        return declaration
    }

    var child: PsiElement = leaf
    var current: PsiElement? = leaf.parent
    while (current != null && current !is SleFile) {
        when (current) {
            // Declarations above, in this block and in the `if` written above
            is SleBlock -> {
                generateSequence(child.prevSibling) { it.prevSibling }
                    .firstNotNullOfOrNull { declarationIn(it, name) }
                    ?.let { return it }
            }

            is SleForStatement -> current.node.getChildren(null)
                .firstOrNull { it.elementType == SleTypes.VARIABLE && it.text == name }
                ?.let { return it.psi }

            // A component only sees its parameters, then the file level
            is SleComponentDefinition -> {
                current.paramList.firstOrNull { !it.isEvent && it.token(SleTypes.VARIABLE)?.text == name }?.let { return it }
                break
            }
        }
        child = current
        current = current.parent
    }

    return symbols.variables[name]
}

/** Last declaration of [name] in [element]: a declaration, or one of the blocks of an `if`. */
private fun declarationIn(element: PsiElement, name: String): PsiElement? = when (element) {
    is SleDeclaration -> element.takeIf { it.variableName == name }
    is SleIfStatement -> ifBlocks(element).firstNotNullOfOrNull { block ->
        block.children.reversed().firstNotNullOfOrNull { declarationIn(it, name) }
    }
    else -> null
}

/** Blocks of an `if` and of its `else if` / `else`. */
private fun ifBlocks(statement: SleIfStatement): List<SleBlock> {
    val blocks = PsiTreeUtil.getChildrenOfTypeAsList(statement, SleBlock::class.java)
    val elseIf = PsiTreeUtil.getChildOfType(statement, SleIfStatement::class.java)

    return blocks + (elseIf?.let { ifBlocks(it) } ?: emptyList())
}
