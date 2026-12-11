package fr.simplecpp.sle

import com.intellij.codeInsight.editorActions.SimpleTokenSetQuoteHandler
import com.intellij.lang.ASTNode
import com.intellij.lang.BracePair
import com.intellij.lang.Commenter
import com.intellij.lang.PairedBraceMatcher
import com.intellij.lang.folding.FoldingBuilderEx
import com.intellij.lang.folding.FoldingDescriptor
import com.intellij.openapi.editor.Document
import com.intellij.openapi.util.TextRange
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiFile
import com.intellij.psi.tree.IElementType
import com.intellij.psi.util.PsiTreeUtil
import fr.simplecpp.sle.psi.*

class SleBraceMatcher : PairedBraceMatcher {
    private val pairs = arrayOf(
        BracePair(SleTypes.LBRACE, SleTypes.RBRACE, true),
        BracePair(SleTypes.LPAREN, SleTypes.RPAREN, false),
        BracePair(SleTypes.LBRACKET, SleTypes.RBRACKET, false),
    )

    override fun getPairs() = pairs
    override fun isPairedBracesAllowedBeforeType(lbraceType: IElementType, contextType: IElementType?) = true
    override fun getCodeConstructStart(file: PsiFile?, openingBraceOffset: Int) = openingBraceOffset
}

/** Closing quote inserted with the opening one, skipped when typed over. */
class SleQuoteHandler : SimpleTokenSetQuoteHandler(SleTypes.STRING)

class SleCommenter : Commenter {
    override fun getLineCommentPrefix() = "// "
    override fun getBlockCommentPrefix(): String? = null
    override fun getBlockCommentSuffix(): String? = null
    override fun getCommentedBlockCommentPrefix(): String? = null
    override fun getCommentedBlockCommentSuffix(): String? = null
}

class SleFoldingBuilder : FoldingBuilderEx() {
    override fun buildFoldRegions(root: PsiElement, document: Document, quick: Boolean): Array<FoldingDescriptor> {
        val result = mutableListOf<FoldingDescriptor>()

        // Blocks between braces on several lines: nodes, components, if / for, styles, states
        PsiTreeUtil.findChildrenOfAnyType(
            root, SleBlock::class.java, SleStyleDefinition::class.java, SleStateBlock::class.java,
        ).forEach { element ->
            val openingBrace = element.node.findChildByType(SleTypes.LBRACE) ?: return@forEach
            val range = TextRange(openingBrace.startOffset, element.textRange.endOffset)
            val multiline = document.getLineNumber(range.startOffset) != document.getLineNumber(range.endOffset)
            if (range.length > 1 && multiline) {
                result += FoldingDescriptor(element.node, range)
            }
        }

        return result.toTypedArray()
    }

    override fun getPlaceholderText(node: ASTNode) = "{...}"

    override fun isCollapsedByDefault(node: ASTNode) = false
}
