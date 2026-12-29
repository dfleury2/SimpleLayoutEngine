package fr.simplecpp.sle

import com.intellij.codeInsight.daemon.impl.HighlightInfo
import com.intellij.codeInsight.navigation.actions.GotoDeclarationAction
import com.intellij.lang.annotation.HighlightSeverity
import com.intellij.psi.PsiErrorElement
import com.intellij.psi.PsiFile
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
        val folders = listOf("examples", "docs/images", "sources/binaries/sle-examples/layouts", "tutorial", "sle-clion-plugin/samples")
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
                :<error descr="Unknown state ':active' (expected: :hover, :pressed, :disabled, :checked, :focus)">active</error> { gap: 2px; }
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

    fun testImagesAndBackgrounds() {
        myFixture.addFileToProject("logo.png", "")
        myFixture.configureByText(
            "images.layout",
            """
            ${'$'}logo = image("logo.png");

            Row #main {
                background: ${'$'}logo right 8px bottom 8px / 48px no-repeat, image("logo.png") center / cover, primary;
                background-image: image("logo.png"), cover, null;
                background-position: right 8px center, left 10%;
                background-repeat: <error descr="background-repeat: invalid value 'space' (expected: repeat, repeat-x, repeat-y, no-repeat)">space</error>;
                background-size: 8px <error descr="background-size: '/' not allowed here">/</error> 8px;
                background-color: <error descr="background-color: image not allowed here">image("logo.png")</error>;
                gap: 1px<error descr="gap: ',' not allowed here">,</error> 2px;
                Image { image: image; fit: <error descr="fit: invalid value 'auto' (expected: contain, cover, fill)">auto</error>; }
                Image { image: image(<error descr="An image path is relative">"/logo.png"</error>); }
            }

            style wrong {
                background: <error descr="background: the color is only allowed in the last layer">primary</error>, muted;
            }

            style size {
                background: ${'$'}logo <error descr="background: a size is written after a position and a '/' (center / cover)">cover</error>;
            }

            style slash {
                background: ${'$'}logo no-repeat <error descr="background: a size after '/' follows a position (center / cover)">/</error> cover;
            }
            """.trimIndent(),
        )

        myFixture.checkHighlighting(false, false, false)
    }

    fun testMarkupAndTextDecoration() {
        myFixture.configureByText(
            "markup.layout",
            """
            style key { font: mono 12px; text-decoration: underline; }

            Column #main {
                Label { text: "<key>R</key> <b>bold</b>"; markup: true; text-decoration: underline line-through; }
                Button { text: "a"; markup: true; text-decoration: none; }
                Label { text: "a"; text-decoration: <error descr="text-decoration: invalid value 'blink' (expected: none, underline, overline, line-through)">blink</error>; }
                Icon { tooltip: "<b>Play</b>"; markup: true; }
                Combo { items: "<b>C</b> major" "D major"; markup: true; }
                Dialog { <error descr="Unknown property 'markup' for Dialog">markup</error>: true; }
            }
            """.trimIndent(),
        )

        myFixture.checkHighlighting(false, false, false)
    }

    fun testStatesOfTheTypes() {
        myFixture.configureByText(
            "states.layout",
            """
            Column #main {
                Toggle { :checked { color: primary; } }
                TextEdit { :focus { border: 1px primary; } }
                Tabs { Tab { title: "A"; :checked { background: primary; } } }
                Tree { TreeItem { text: "A"; open: true; selected: true; :checked { color: primary; } on change: open(); } }
                ContextMenu { open-on: click; open: true; on change: open(); MenuItem { checked: true; :checked { color: primary; } } }
                Row { :<error descr="Row has no state ':checked' (expected: :hover, :pressed, :disabled)">checked</error> { gap: 1px; } }
                Row { :hover { <error descr="'enabled' is not allowed in a state block">enabled</error>: false; } }
            }
            """.trimIndent(),
        )

        myFixture.checkHighlighting(false, false, false)
    }

    /** Types, properties and events of [SleSchema], against the tables of the specification. */
    fun testSchemaMatchesTheSpecification() {
        val lines = File(repository, "docs/language.md").readLines()
        fun cells(line: String) = line.trim().trim('|').split("|").map { it.trim() }
        fun names(cell: String) = Regex("`([^`]+)`").findAll(cell).map { it.groupValues[1] }.toList()
        val failures = mutableListOf<String>()

        // § 10: one column per type, one row per property that a node keeps; an empty cell is a property not accepted
        val header = lines.indexOfFirst { it.startsWith("| Property | virtual root |") }
        assertTrue("table of the fallbacks not found", header >= 0)
        val types = cells(lines[header]).drop(2).map { names(it).single() }
        assertEquals(types.toSet(), SleSchema.types.keys)
        val rows = lines.drop(header + 2).takeWhile { it.startsWith("|") }.map { cells(it) }
        val kept = rows.map { names(it[0]).single() }
        for (row in rows) {
            val property = names(row[0]).single()
            types.forEachIndexed { index, type ->
                val accepted = row.getOrElse(index + 2) { "" }.isNotEmpty()
                if ((SleSchema.types.getValue(type).property(property) != null) != accepted) {
                    failures += "$type.$property: ${if (accepted) "missing" else "not in the specification"}"
                }
            }
        }

        // The others: the shorthands and the sides
        val shorthands = setOf("font", "flex", "grow", "background", "background-position")
        val side = Regex("(margin|padding|border)-(top|right|bottom|left)")
        SleSchema.allProperties.keys.filter { it !in kept && it !in shorthands && !side.matches(it) }.forEach {
            failures += "$it: not in the specification"
        }

        // § 9: role of each property
        SleSchema.allProperties.keys.filter { it !in SleSchema.propertyRoles }.forEach { failures += "$it: no role" }

        // § 12: events written for a type by its name
        val events = lines.indexOfFirst { it.startsWith("| Event | Widgets |") }
        lines.drop(events + 2).takeWhile { it.startsWith("|") }.map { cells(it) }.forEach { row ->
            val event = names(row[0]).single()
            val listed = names(row[1])
            val expected = if (row[1].startsWith("all")) SleSchema.types.keys - listed.toSet() - "Tooltip" else listed.toSet()
            expected.filter { event !in SleSchema.types.getValue(it).events }.forEach { failures += "$it: event $event missing" }
        }

        assertTrue(failures.joinToString("\n"), failures.isEmpty())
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

    fun testCompletionOfTheTextDecorations() {
        myFixture.configureByText("a.layout", "Label #main {\n    text-decoration: <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "none", "underline", "overline", "line-through")
    }

    fun testCompletionOfTheColors() {
        myFixture.configureByText("a.layout", "Row #main {\n    background: <caret>\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "primary", "muted", "lighten", "contrast")
    }

    fun testCompletionOfABackground() {
        myFixture.configureByText("a.layout", "Row #main {\n    background: image(\"a.png\") <caret>\n}")
        val before = myFixture.completeBasic().map { it.lookupString }
        assertContainsElements(before, "center", "no-repeat", "content-box", "primary", "image")
        assertDoesntContain(before, "cover")

        myFixture.configureByText("b.layout", "Row #main {\n    background: image(\"a.png\") center / <caret>\n}")
        assertContainsElements(myFixture.completeBasic().map { it.lookupString }, "cover", "contain", "auto")
    }

    fun testCompletionOfAnImage() {
        myFixture.configureByText("a.layout", "Row #main {\n    Image { image: cover; }\n    Image { image: <caret> }\n}")
        val items = myFixture.completeBasic().map { it.lookupString }

        assertContainsElements(items, "image", "cover")
        assertDoesntContain(items, "primary")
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

    fun testGotoImage() {
        val image = myFixture.addFileToProject("images/logo.png", "")
        myFixture.configureByText("a.layout", "${'$'}logo = image(\"images/lo<caret>go.png\");")
        val target = GotoDeclarationAction.findAllTargetElements(project, myFixture.editor, myFixture.caretOffset).single()

        assertEquals(image.virtualFile, (target as PsiFile).virtualFile)
    }

    fun testGotoStyle() {
        myFixture.configureByText("a.layout", "style accent { gap: 1px; }\nRow #main {\n    use acc<caret>ent;\n}")
        val target = GotoDeclarationAction.findAllTargetElements(project, myFixture.editor, myFixture.caretOffset).single()

        assertInstanceOf(target, SleStyleDefinition::class.java)
    }
}
