package fr.simplecpp.sle

import com.intellij.lang.documentation.AbstractDocumentationProvider
import com.intellij.lang.documentation.DocumentationMarkup
import com.intellij.openapi.editor.Editor
import com.intellij.openapi.util.text.StringUtil
import com.intellij.psi.PsiElement
import com.intellij.psi.PsiFile
import com.intellij.psi.util.elementType
import fr.simplecpp.sle.psi.*

/** Quick documentation (Ctrl+Q, hover): types, properties, keywords of a property, events, states, colors. */
class SleDocumentationProvider : AbstractDocumentationProvider() {

    /** The documented element is the token under the caret itself. */
    override fun getCustomDocumentationElement(
        editor: Editor,
        file: PsiFile,
        contextElement: PsiElement?,
        targetOffset: Int,
    ): PsiElement? = contextElement?.takeIf { documentationOf(it) != null }

    override fun generateDoc(element: PsiElement?, originalElement: PsiElement?): String? = element?.let { documentationOf(it) }

    override fun generateHoverDoc(element: PsiElement, originalElement: PsiElement?): String? = documentationOf(element)

    private fun documentationOf(leaf: PsiElement): String? {
        val parent = leaf.parent ?: return null
        val text = leaf.text

        return when (leaf.elementType) {
            SleTypes.TYPE_NAME -> when (parent) {
                is SleNode, is SleNodeRef, is SleStyleDefinition -> typeDocumentation(text, leaf)
                else -> null
            }
            SleTypes.NAME -> when (parent) {
                is SleProperty -> propertyDocumentation(text, parent)
                is SleSymbol -> symbolDocumentation(text, parent)
                is SleImageFile -> section("image(\"file.png\")", "PNG file, searched like an import: next to this file first (§ 9.21)")
                is SleHandler -> SleSchema.eventRoles[text]?.let { section("event $text", it) }
                is SleStateBlock -> stateDocumentation(text)
                else -> null
            }
            SleTypes.RGB, SleTypes.LIGHTEN, SleTypes.DARKEN, SleTypes.MIX, SleTypes.CONTRAST ->
                section("$text${SleSchema.colorFunctions[text]}", "function that computes a color (§ 11.1)")
            else -> null
        }
    }

    private fun typeDocumentation(name: String, context: PsiElement): String? {
        // Component written in a file
        val symbols = SleSymbols.of(context.containingFile)
        val component = symbols.components[name]
        if (component != null) {
            val parameters = component.definition.paramList.joinToString(", ") { it.text }
            val root = component.rootType ?: "?"
            return section("component $name($parameters)", "root: $root, in ${component.definition.containingFile.name}")
        }

        // Builtin type
        val type = SleSchema.types[name] ?: return null
        val events = type.events.joinToString(", ").ifEmpty { "none" }
        val states = type.states.joinToString(", ") { ":$it" }.ifEmpty { "none" }
        val properties = type.properties.joinToString(", ") { it.name }

        return section(name, type.role, listOf("Events" to events, "States" to states, "Properties" to properties))
    }

    private fun propertyDocumentation(name: String, property: SleProperty): String? {
        val symbols = SleSymbols.of(property.containingFile)
        val info = typeInfoOf(blockOwnerOf(property), symbols)
        if (info != null && name in info.parameters) {
            return section(name, "parameter of the component")
        }

        val definition = info?.properties?.get(name) ?: SleSchema.allProperties[name] ?: return null
        val keywords = definition.keywords.joinToString(", ")
        val values = when {
            definition.kind == PropertyKind.ENUM -> keywords
            keywords.isEmpty() -> definition.kind.description
            else -> "${definition.kind.description} ($keywords)"
        }
        val types = SleSchema.typesWithProperty(name).joinToString(", ")

        return section(name, SleSchema.propertyRoles[name].orEmpty(), listOf("Values" to values, "Widgets" to types))
    }

    private fun symbolDocumentation(name: String, symbol: SleSymbol): String? {
        if (name in SleSchema.engineColors) {
            return section(name, "color of the engine, given by the host (§ 11.2)")
        }
        val property = generateSequence(symbol.parent) { it.parent }.filterIsInstance<SleProperty>().firstOrNull() ?: return null
        val definition = SleSchema.allProperties[property.propertyName] ?: return null
        if (name !in definition.keywords) {
            return null
        }

        return section(name, "keyword of ${definition.name}", listOf("Values" to definition.keywords.joinToString(", ")))
    }

    private fun stateDocumentation(state: String): String? {
        val description = when (state) {
            SleSchema.HOVER -> "the pointer is over the node, or over a node that it contains"
            SleSchema.PRESSED -> "the left button is held down on the node, and the release would be a click for it"
            SleSchema.DISABLED -> "the node is not enabled, or is in such a node"
            SleSchema.CHECKED -> "the Tab is the chosen one, the TreeItem is selected, the Toggle or the MenuItem is checked"
            SleSchema.FOCUS -> "the TextEdit is being edited"
            else -> return null
        }

        return section(":$state", "$description (§ 5.11)")
    }

    private fun section(title: String, description: String, rows: List<Pair<String, String>> = emptyList()): String {
        val table = rows.joinToString("") { (label, value) ->
            "<tr><td valign='top' class='section'><p>${StringUtil.escapeXmlEntities(label)}:</td>" +
                "<td valign='top'>${StringUtil.escapeXmlEntities(value)}</td></tr>"
        }
        val sections = if (rows.isEmpty()) "" else DocumentationMarkup.SECTIONS_START + table + DocumentationMarkup.SECTIONS_END

        return DocumentationMarkup.DEFINITION_START + StringUtil.escapeXmlEntities(title) + DocumentationMarkup.DEFINITION_END +
            DocumentationMarkup.CONTENT_START + StringUtil.escapeXmlEntities(description) + DocumentationMarkup.CONTENT_END +
            sections
    }
}
