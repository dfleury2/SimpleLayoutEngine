package fr.simplecpp.sle

import com.intellij.lang.Language
import com.intellij.openapi.fileTypes.LanguageFileType
import com.intellij.openapi.util.IconLoader
import javax.swing.Icon

/** Language of the `.layout` files (SimpleLayout). The id "SLE" is the one of plugin.xml. */
object SleLanguage : Language("SLE") {
    private fun readResolve(): Any = SleLanguage

    override fun getDisplayName() = "SimpleLayout"
}

object SleIcons {
    @JvmField
    val FILE: Icon = IconLoader.getIcon("/icons/sle.svg", SleIcons::class.java)
}

object SleFileType : LanguageFileType(SleLanguage) {
    override fun getName() = "SimpleLayout"
    override fun getDescription() = "SimpleLayout layout file"
    override fun getDefaultExtension() = "layout"
    override fun getIcon() = SleIcons.FILE
}
