package fr.simplecpp.sle

import com.intellij.openapi.util.TextRange

/** Parts of a string literal (§ 3.3): interpolated expressions and lone braces. */
data class StringParts(
    /** `{` … `}`, braces included, relative to the start of the literal. */
    val interpolations: List<TextRange>,
    /** Lone braces: an unclosed `{` or a `}` without `{`. */
    val loneBraces: List<TextRange>,
)

/**
 * Splits the literal [literal] (with its quotes): `{` … `}` contains an expression, `{{` and `}}`
 * give literal braces, an escape `\x` is skipped.
 */
fun stringParts(literal: String): StringParts {
    val interpolations = mutableListOf<TextRange>()
    val loneBraces = mutableListOf<TextRange>()
    val end = if (literal.length >= 2 && literal.endsWith("\"")) literal.length - 1 else literal.length
    var index = 1
    while (index < end) {
        val character = literal[index]
        val next = if (index + 1 < end) literal[index + 1] else '\u0000'
        when {
            character == '\\' -> index += 2

            // Literal braces
            character == '{' && next == '{' -> index += 2
            character == '}' && next == '}' -> index += 2

            // Interpolated expression, up to its closing brace
            character == '{' -> {
                val closing = literal.indexOf('}', index + 1).takeIf { it in 0 until end }
                if (closing == null) {
                    loneBraces += TextRange(index, index + 1)
                    index++
                } else {
                    interpolations += TextRange(index, closing + 1)
                    index = closing + 1
                }
            }

            character == '}' -> {
                loneBraces += TextRange(index, index + 1)
                index++
            }

            else -> index++
        }
    }

    return StringParts(interpolations, loneBraces)
}
