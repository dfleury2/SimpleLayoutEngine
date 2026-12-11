package fr.simplecpp.sle

import com.intellij.codeInsight.daemon.impl.HighlightInfo
import com.intellij.codeInsight.navigation.actions.GotoDeclarationAction
import com.intellij.lang.annotation.HighlightSeverity
import com.intellij.psi.PsiErrorElement
import com.intellij.psi.util.PsiTreeUtil
import com.intellij.testFramework.fixtures.BasePlatformTestCase
import fr.simplecpp.sle.psi.SleStyleDefinition
import java.io.File

class SleFixtureTest : BasePlatformTestCase() {

    /** Root of the repository: the tests read its .layout files. */
    private val repository = File(System.getProperty("sle.repository") ?: "..").canonicalFile

    override fun getTestDataPath(): String = repository.path

    private fun errors(): List<HighlightInfo> =
        myFixture.doHighlighting().filter { it.severity == HighlightSeverity.ERROR }

    // --- The files of the repository: no syntax error, no error of the checks -------------------

    fun testLayoutsOfTheRepositoryHaveNoError() {
        val folders = listOf("examples", "docs/images", "sources/binaries/sle-examples/layouts", "sle-clion-plugin/samples")
        folders.forEach { myFixture.copyDirectoryToProject(it, it) }

        val failures = mutableListOf<String>()
        for (folder in folders) {
            File(repository, folder).walkTopDown().filter { it.extension == "layout" }.forEach { file ->
                val path = file.relativeTo(repository).invariantSeparatorsPath
                myFixture.configureFromTempProjectFile(path)

                // Syntax
                PsiTreeUtil.findChildrenOfType(myFixture.file, PsiErrorElement::class.java).forEach { error ->
                    failures += "$path: syntax: ${error.errorDescription} at ${error.textOffset}"
                }

                // Checks of the annotator
                errors().forEach { error ->
                    failures += "$path: ${error.description} ('${myFixture.file.text.substring(error.startOffset, error.endOffset)}')"
                }
            }
        }

        assertTrue(failures.joinToString("\n"), failures.isEmpty())
    }

    // --- Checks -----------------------------------------------------------------------------------

    fun testChecks() {
        myFixture.configureByText(
            "checks.layout",
            """
            style accent { background: primary; }

            Row #main {
                <error descr="Unknown property 'text' for Row">text</error>: "x";
                align: <error descr="align: invalid value 'middle' (expected: start, center, end, stretch)">middle</error>;
                background: <error descr="background: invalid color 'primry'">primry</error>;
                color: <error descr="Invalid color: #rrggbb or #rrggbbaa expected">#add</error>;
                :<error descr="Unknown state ':focus' (expected: :hover, :pressed, :disabled)">focus</error> { gap: 2px; }
                gap: 1px;
                <error descr="Property 'gap' already written in this block">gap</error>: 2px;
                use accent <error descr="Unknown style 'missing'">missing</error>;
                on <error descr="Unknown event 'change' for Row (expected: click, right-click, double-click)">change</error>: go();
                Label { text: "{${'$'}x} <error descr="Lone brace in a string: write {{ or }} for a literal brace">}</error>"; }
                Row <error descr="No node #nowhere at file level, here or in the imported files">#nowhere</error>;
            }
            """.trimIndent(),
        )

        myFixture.checkHighlighting(false, false, false)
    }

    fun testComponentInstance() {
        myFixture.configureByText(
            "component.layout",
            """
            component Caption(${'$'}caption, event change) {
                Row {
                    Label { text: ${'$'}caption; }
                    on click: trigger change(${'$'}caption);
                }
            }

            Column #main {
                Caption {
                    caption: "Key";
                    gap: 4px;
                    <error descr="Unknown property 'items' for component Caption (root Row)">items</error>: 1;
                    on change: set(${'$'}value);
                }
            }
            """.trimIndent(),
        )

        myFixture.checkHighlighting(false, false, false)
    }

    // --- Completion -------------------------------------------------------------------------------

    fun testCompletionOfTheProperties() {
        myFixture.configureByText("a.layout", "Row #main {\n    <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "gap", "align", "padding", "use", "on", "if", "Label")
        assertDoesntContain(items, "text", "import")
    }

    fun testCompletionOfTheKeywordsOfAProperty() {
        myFixture.configureByText("a.layout", "Row #main {\n    justify: <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "start", "center", "end", "space-between")
    }

    fun testCompletionOfTheColors() {
        myFixture.configureByText("a.layout", "Row #main {\n    background: <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "primary", "muted", "lighten", "contrast")
    }

    fun testCompletionOfTheEvents() {
        myFixture.configureByText("a.layout", "Slider #main {\n    on <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "change", "release", "click")
        assertDoesntContain(items, "submit")
    }

    fun testCompletionOfTheStates() {
        myFixture.configureByText("a.layout", "MenuItem #main {\n    :<caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "hover", "disabled")
        assertDoesntContain(items, "pressed")
    }

    fun testCompletionOfTheStyles() {
        myFixture.configureByText("a.layout", "style accent { gap: 1px; }\nstyle Label { gap: 1px; }\nRow #main {\n    use <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "accent")
        assertDoesntContain(items, "Label")
    }

    // --- Navigation -------------------------------------------------------------------------------

    fun testGotoStyle() {
        myFixture.configureByText("a.layout", "style accent { gap: 1px; }\nRow #main {\n    use acc<caret>ent;\n}")
        val target = GotoDeclarationAction.findAllTargetElements(project, myFixture.editor, myFixture.caretOffset).single()

        assertInstanceOf(target, SleStyleDefinition::class.java)
    }
}
