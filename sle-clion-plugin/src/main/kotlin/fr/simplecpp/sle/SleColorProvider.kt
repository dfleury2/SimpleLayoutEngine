package fr.simplecpp.sle

import com.intellij.openapi.command.WriteCommandAction
import com.intellij.openapi.editor.ElementColorProvider
import com.intellij.psi.PsiDocumentManager
import com.intellij.psi.PsiElement
import com.intellij.psi.util.elementType
import fr.simplecpp.sle.psi.SleColor
import fr.simplecpp.sle.psi.SleLiteral
import fr.simplecpp.sle.psi.SleTypes
import java.awt.Color
import kotlin.math.roundToInt

/** Square of the color in the gutter for `#rrggbb[aa]` and `rgb(r, g, b[, a])`, with a color picker. */
class SleColorProvider : ElementColorProvider {
    override fun getColorFrom(element: PsiElement): Color? {
        val color = element.parent as? SleColor ?: return null

        return when (element.elementType) {
            SleTypes.HASH -> parseHexColor(element.text)
            SleTypes.RGB -> rgbComponents(color)?.let { rgbColor(it) }
            else -> null
        }
    }

    override fun setColorTo(element: PsiElement, color: Color) {
        val colorElement = element.parent as? SleColor ?: return
        val file = element.containingFile
        val document = PsiDocumentManager.getInstance(element.project).getDocument(file) ?: return

        // Same notation as the one written
        val text = when (element.elementType) {
            SleTypes.HASH -> formatHexColor(color)
            SleTypes.RGB -> formatRgbColor(color)
            else -> return
        }
        val range = if (element.elementType == SleTypes.HASH) element.textRange else colorElement.textRange
        WriteCommandAction.runWriteCommandAction(element.project, "Change Color", null, {
            document.replaceString(range.startOffset, range.endOffset, text)
            PsiDocumentManager.getInstance(element.project).commitDocument(document)
        }, file)
    }

    /** Numbers of `rgb(…)` when they are all literals without unit, otherwise null. */
    private fun rgbComponents(color: SleColor): List<Double>? {
        val arguments = color.children
        if (arguments.any { it !is SleLiteral }) {
            return null
        }
        val numbers = arguments.map { argument ->
            val number = argument.node.findChildByType(SleTypes.NUMBER)?.text ?: return null
            number.toDoubleOrNull() ?: return null
        }

        return numbers.takeIf { it.size == RGB_COUNT || it.size == RGBA_COUNT }
    }

    private companion object {
        const val RGB_COUNT = 3
        const val RGBA_COUNT = 4
        const val MAX_CHANNEL = 255
        const val HEX_RGB_LENGTH = 7
        const val HEX_RGBA_LENGTH = 9
        const val HEX_RADIX = 16

        fun parseHexColor(text: String): Color? {
            if (text.length != HEX_RGB_LENGTH && text.length != HEX_RGBA_LENGTH) {
                return null
            }
            val channels = text.drop(1).chunked(2).map { it.toIntOrNull(HEX_RADIX) ?: return null }
            val alpha = channels.getOrElse(RGB_COUNT) { MAX_CHANNEL }

            return Color(channels[0], channels[1], channels[2], alpha)
        }

        /** `rgb(r, g, b, a)`: channels from 0 to 255, opacity from 0 to 1. */
        fun rgbColor(numbers: List<Double>): Color {
            val channels = numbers.take(RGB_COUNT).map { it.roundToInt().coerceIn(0, MAX_CHANNEL) }
            val opacity = numbers.getOrElse(RGB_COUNT) { 1.0 }.coerceIn(0.0, 1.0)

            return Color(channels[0], channels[1], channels[2], (opacity * MAX_CHANNEL).roundToInt())
        }

        fun formatHexColor(color: Color): String {
            val rgb = "#%02x%02x%02x".format(color.red, color.green, color.blue)

            return if (color.alpha == MAX_CHANNEL) rgb else rgb + "%02x".format(color.alpha)
        }

        fun formatRgbColor(color: Color): String {
            if (color.alpha == MAX_CHANNEL) {
                return "rgb(${color.red}, ${color.green}, ${color.blue})"
            }
            val opacity = "%.2f".format(java.util.Locale.ROOT, color.alpha.toDouble() / MAX_CHANNEL).trimEnd('0').trimEnd('.')

            return "rgb(${color.red}, ${color.green}, ${color.blue}, $opacity)"
        }
    }
}
