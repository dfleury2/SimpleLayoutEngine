package fr.simplecpp.sle

import com.intellij.icons.AllIcons
import com.intellij.ide.projectView.PresentationData
import com.intellij.ide.structureView.StructureViewModel
import com.intellij.ide.structureView.StructureViewModelBase
import com.intellij.ide.structureView.StructureViewTreeElement
import com.intellij.ide.structureView.TreeBasedStructureViewBuilder
import com.intellij.ide.util.treeView.smartTree.SortableTreeElement
import com.intellij.lang.PsiStructureViewFactory
import com.intellij.navigation.ItemPresentation
import com.intellij.openapi.editor.Editor
import com.intellij.psi.NavigatablePsiElement
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiFile
import com.intellij.psi.util.PsiTreeUtil
import fr.simplecpp.sle.psi.*

/** Structure view: imports, variables, styles, components and the tree of the nodes. */
class SleStructureViewFactory : PsiStructureViewFactory {
    override fun getStructureViewBuilder(psiFile: PsiFile) = object : TreeBasedStructureViewBuilder() {
        override fun createStructureViewModel(editor: Editor?): StructureViewModel = SleStructureViewModel(psiFile, editor)
    }
}

private class SleStructureViewModel(file: PsiFile, editor: Editor?) :
    StructureViewModelBase(file, editor, SleStructureElement(file as NavigatablePsiElement)),
    StructureViewModel.ElementInfoProvider {

    init {
        withSuitableClasses(
            SleImportStatement::class.java, SleDeclaration::class.java, SleStyleDefinition::class.java,
            SleStateBlock::class.java, SleComponentDefinition::class.java, SleNode::class.java, SleNodeRef::class.java,
        )
    }

    override fun isAlwaysShowsPlus(element: StructureViewTreeElement) = false

    override fun isAlwaysLeaf(element: StructureViewTreeElement): Boolean {
        val value = element.value

        return value is SleImportStatement || value is SleDeclaration || value is SleNodeRef || value is SleStateBlock
    }
}

private class SleStructureElement(private val element: NavigatablePsiElement) : StructureViewTreeElement, SortableTreeElement {
    override fun getValue(): Any = element
    override fun navigate(requestFocus: Boolean) = element.navigate(requestFocus)
    override fun canNavigate() = element.canNavigate()
    override fun canNavigateToSource() = element.canNavigateToSource()
    override fun getAlphaSortKey() = presentation.presentableText.orEmpty()

    override fun getPresentation(): ItemPresentation = when (element) {
        is SleFile -> PresentationData(element.name, null, SleIcons.FILE, null)
        is SleImportStatement -> PresentationData(element.path.orEmpty(), "import", AllIcons.Nodes.Include, null)
        is SleDeclaration -> PresentationData(element.variableName, null, AllIcons.Nodes.Variable, null)
        is SleStyleDefinition -> {
            val kind = if (element.isTypeStyle) "type style" else "style"
            PresentationData(element.styleName.orEmpty(), kind, AllIcons.Nodes.Template, null)
        }
        is SleStateBlock -> PresentationData(":${element.stateName.orEmpty()}", null, AllIcons.Nodes.Annotationtype, null)
        is SleComponentDefinition -> {
            val parameters = element.paramList.joinToString(", ") { it.text }
            PresentationData("${element.componentName.orEmpty()}($parameters)", "component", AllIcons.Nodes.AbstractClass, null)
        }
        is SleNode -> PresentationData(listOfNotNull(element.typeText, element.nodeIdText).joinToString(" "), null, AllIcons.Nodes.Class, null)
        is SleNodeRef -> PresentationData("${element.typeText.orEmpty()} ${element.nodeIdText.orEmpty()}", "NodeRef", AllIcons.Nodes.Tag, null)
        else -> PresentationData(element.text, null, null, null)
    }

    override fun getChildren(): Array<StructureViewTreeElement> {
        val children: List<PsiElement> = when (element) {
            is SleFile -> element.children.filter {
                it is SleImportStatement || it is SleDeclaration || it is SleStyleDefinition || it is SleComponentDefinition || it is SleNode
            }
            is SleStyleDefinition -> PsiTreeUtil.getChildrenOfTypeAsList(element, SleStateBlock::class.java)
            is SleComponentDefinition -> listOfNotNull(element.rootNode)
            is SleNode -> element.block?.let { childNodes(it) }.orEmpty()
            else -> emptyList()
        }

        return children.filterIsInstance<NavigatablePsiElement>().map { SleStructureElement(it) }.toTypedArray()
    }

    /** Child nodes of a block, through the `if` and the `for`, which are transparent. */
    private fun childNodes(block: SleBlock): List<PsiElement> = block.children.flatMap { nodesOf(it) }

    /** A node, or the nodes of the blocks of an `if` (and of its `else if`) or of a `for`. */
    private fun nodesOf(element: PsiElement): List<PsiElement> = when (element) {
        is SleNode, is SleNodeRef -> listOf(element)
        is SleIfStatement, is SleForStatement ->
            PsiTreeUtil.getChildrenOfTypeAsList(element, SleBlock::class.java).flatMap { childNodes(it) } +
                PsiTreeUtil.getChildrenOfTypeAsList(element, SleIfStatement::class.java).flatMap { nodesOf(it) }
        else -> emptyList()
    }
}
