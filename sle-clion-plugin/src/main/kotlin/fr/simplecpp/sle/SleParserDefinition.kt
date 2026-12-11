package fr.simplecpp.sle

import com.intellij.lang.ASTNode
import com.intellij.lang.ParserDefinition
import com.intellij.openapi.project.Project
import com.intellij.psi.FileViewProvider
import com.intellij.psi.PsiElement
import com.intellij.psi.tree.IFileElementType
import fr.simplecpp.sle.parser.SleParser
import fr.simplecpp.sle.psi.SleFile
import fr.simplecpp.sle.psi.SleTokenSets
import fr.simplecpp.sle.psi.SleTypes

class SleParserDefinition : ParserDefinition {
    override fun createLexer(project: Project?) = SleLexer()
    override fun createParser(project: Project?) = SleParser()
    override fun getFileNodeType() = FILE
    override fun getWhitespaceTokens() = SleTokenSets.WHITESPACE
    override fun getCommentTokens() = SleTokenSets.COMMENTS
    override fun getStringLiteralElements() = SleTokenSets.STRINGS
    override fun createElement(node: ASTNode): PsiElement = SleTypes.Factory.createElement(node)
    override fun createFile(viewProvider: FileViewProvider) = SleFile(viewProvider)

    companion object {
        val FILE = IFileElementType(SleLanguage)
    }
}
