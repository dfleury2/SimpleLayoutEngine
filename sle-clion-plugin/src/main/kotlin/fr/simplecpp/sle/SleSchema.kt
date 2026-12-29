package fr.simplecpp.sle

/**
 * Builtin types of the language, their properties and their events, as the engine declares them
 * (`sources/libraries/simple-layout-engine/src/widget_type.cpp`, `docs/language.md` § 8 to 12).
 * Keep this file in step with the engine when a type or a property changes.
 */
enum class PropertyKind(val description: String) {
    SIZE("size: px, dpx, % or auto"),
    LENGTH("length: px or dpx"),
    NUMBER("number without unit"),
    FLEX("grow shrink basis, or grow alone"),
    SPACING("1, 2 or 4 lengths"),
    BOOL("boolean"),
    FONT("[family] [weight] [style] [size]"),
    FONT_NAME("font family"),
    FONT_SIZE("font size: px, dpx or em"),
    ENUM("keyword"),
    COLOR("color"),
    TEXT("text"),
    ICON("icon name"),
    BORDER("thickness color"),
    IMAGE("image(\"file.png\"), name of an image loaded by the host, or null"),
    BACKGROUND("layers separated by commas: [image] [position [/ size]] [repeat] [origin] [color]"),
    BACKGROUND_IMAGE("images separated by commas: image(\"file.png\"), name of an image loaded by the host, or null"),
    BACKGROUND_POSITION("places separated by commas: 1 to 4 of a side, center, a length or a %"),
    BACKGROUND_KEYWORDS("keywords, or lengths, separated by commas"),
    ANY("any value"),
}

data class PropertyDef(
    val name: String,
    val kind: PropertyKind,
    val keywords: List<String> = emptyList(),
) {
    /** The property takes several layers separated by commas. */
    val hasLayers: Boolean
        get() = kind == PropertyKind.BACKGROUND || kind == PropertyKind.BACKGROUND_IMAGE ||
            kind == PropertyKind.BACKGROUND_POSITION || kind == PropertyKind.BACKGROUND_KEYWORDS

    /** The property takes `image("file.png")`. */
    val acceptsImage: Boolean
        get() = kind == PropertyKind.IMAGE || kind == PropertyKind.BACKGROUND || kind == PropertyKind.BACKGROUND_IMAGE ||
            kind == PropertyKind.ANY
}

data class WidgetType(
    val name: String,
    val role: String,
    val properties: List<PropertyDef>,
    val events: List<String>,
    /** States accepted in its state blocks. */
    val states: List<String>,
) {
    private val byName = properties.associateBy { it.name }

    fun property(name: String): PropertyDef? = byName[name]

    fun acceptsState(state: String): Boolean = state in states
}

object SleSchema {
    const val HOVER = "hover"
    const val PRESSED = "pressed"
    const val DISABLED = "disabled"
    const val CHECKED = "checked"
    const val FOCUS = "focus"

    /** Names allowed after `:` in a state block. */
    val states = listOf(HOVER, PRESSED, DISABLED, CHECKED, FOCUS)

    /** States of a node that reacts to the pointer, of a row of a menu, and of a type without states. */
    private val pointerStates = listOf(HOVER, PRESSED, DISABLED)
    private val menuStates = listOf(HOVER, DISABLED)
    private val noStates = emptyList<String>()

    /** The six colors of the engine, given by the host (§ 11.2). */
    val engineColors = listOf("background", "foreground", "control", "border", "primary", "muted")

    /** Functions that compute a color (§ 11.1), with their parameters. */
    val colorFunctions = linkedMapOf(
        "rgb" to "(r, g, b) or (r, g, b, a)",
        "lighten" to "(color, percent)",
        "darken" to "(color, percent)",
        "mix" to "(color1, color2, percent of color2)",
        "contrast" to "(color)",
    )

    /** Notation of the image of a file (§ 9.22): a name, not a keyword of the grammar. */
    const val IMAGE_FUNCTION = "image"

    // --- Keywords of the backgrounds (§ 9.3) -----------------------------------------------------

    val horizontalPositions = listOf("left", "center", "right")
    val verticalPositions = listOf("top", "center", "bottom")
    val positions = (horizontalPositions + verticalPositions).distinct()
    val backgroundSizes = listOf("auto", "cover", "contain")
    val backgroundRepeats = listOf("repeat", "repeat-x", "repeat-y", "no-repeat")
    val backgroundOrigins = listOf("padding-box", "content-box")

    /** Role of each property, from the table of § 9. */
    val propertyRoles: Map<String, String> = mapOf(
        "align" to "place of the children on the cross axis",
        "anchor" to "place in a Stack, or of a Dialog in the root",
        "background" to "shorthand of the background-*",
        "background-color" to "background color",
        "background-image" to "background images",
        "background-origin" to "area in which the background images are placed",
        "background-position" to "place of the background images",
        "background-position-x" to "place of the background images, horizontal",
        "background-position-y" to "place of the background images, vertical",
        "background-repeat" to "repeat of the background images",
        "background-size" to "size of the background images",
        "border" to "border of all the sides",
        "border-top" to "border of the top side",
        "border-right" to "border of the right side",
        "border-bottom" to "border of the bottom side",
        "border-left" to "border of the left side",
        "box-color" to "color of the box of a checked Toggle",
        "cell-height" to "height of the rows of a Grid",
        "checked" to "check mark of a MenuItem",
        "color" to "color of the text, of the icons or of the line",
        "columns" to "number of columns of a Grid",
        "content-align" to "place of the content of a Button",
        "direction" to "scrolling axes of a Scroll",
        "enabled" to "node usable or not",
        "fit" to "place of the image in an Image",
        "flex" to "shorthand of flex-grow, flex-shrink and flex-basis",
        "flex-basis" to "size before the sharing of the free space",
        "flex-grow" to "share of the free space",
        "flex-shrink" to "share of the reduction when space is missing",
        "font" to "shorthand of font-name, font-weight, font-style and font-size",
        "font-name" to "font family",
        "font-size" to "font size",
        "font-style" to "italic or not",
        "font-weight" to "regular or bold",
        "gap" to "space between the children",
        "grow" to "shorthand of flex: N 0 auto",
        "height" to "height of the node",
        "icon" to "icon shown",
        "icon-size" to "size of the icon of a Button or a TreeItem",
        "image" to "image shown",
        "items" to "choices of a Combo",
        "justify" to "distribution of the children on the main axis",
        "length" to "length of a Separator",
        "letter-spacing" to "space between the letters",
        "margin" to "space around the node",
        "margin-top" to "space above the node",
        "margin-right" to "space on the right of the node",
        "margin-bottom" to "space below the node",
        "margin-left" to "space on the left of the node",
        "markup" to "tags of the text, of the items and of the tooltip read: <b>, <i>, <u>, <s>, names of styles, <style …>",
        "max" to "upper bound of a Slider",
        "max-height" to "maximum height",
        "max-width" to "maximum width",
        "min" to "lower bound of a Slider",
        "min-height" to "minimum height",
        "min-width" to "minimum width",
        "multiline" to "TextEdit on several lines",
        "opacity" to "opacity of the text, of the icon or of the image",
        "open" to "sub-items of a TreeItem shown, ContextMenu open",
        "open-on" to "click that opens a ContextMenu",
        "orientation" to "direction of a Separator",
        "overflow" to "what becomes of a text that is too wide",
        "padding" to "space between the edge and the content",
        "padding-top" to "space between the top edge and the content",
        "padding-right" to "space between the right edge and the content",
        "padding-bottom" to "space between the bottom edge and the content",
        "padding-left" to "space between the left edge and the content",
        "placeholder" to "text shown by an empty TextEdit",
        "rounding" to "radius of the corners",
        "selected" to "TreeItem selected by the host",
        "shortcut" to "keys shown by a MenuItem",
        "size" to "size of an Icon",
        "step" to "gap between two values of a Slider",
        "stroke" to "thickness of the strokes of an Icon",
        "text" to "text shown",
        "text-align" to "alignment of the text",
        "text-decoration" to "lines under, over or through the text",
        "thickness" to "thickness of a Separator or of a Splitter",
        "title" to "text of the title bar of a Dialog, or of a Tab",
        "title-background" to "background of the title bar of a Dialog",
        "tooltip" to "text of the tooltip of the node",
        "value" to "value shown by a control",
        "visible" to "node shown or not",
        "width" to "width of the node",
        "x" to "horizontal offset from anchor",
        "y" to "vertical offset from anchor",
        "zoom" to "factor on the px and the fonts",
    )

    /** Role of each event, from the table of § 12.1. */
    val eventRoles: Map<String, String> = mapOf(
        "click" to "left button released on the pressed node",
        "right-click" to "right button released on the pressed node",
        "double-click" to "second press of the left button",
        "change" to "change of the value; \$value is the new value",
        "release" to "end of the drag of a Slider; \$value is the number",
        "submit" to "Enter key in a TextEdit, except multiline; \$value is the string",
        "close" to "cross of the title bar of a Dialog, Escape or backdrop of an Overlay",
    )

    // --- Groups of properties, as in widget_type.cpp ---------------------------------------------

    /** Lines on a text: one or more keywords. */
    private val textDecoration =
        PropertyDef("text-decoration", PropertyKind.ENUM, listOf("none", "underline", "overline", "line-through"))

    private val anchorKeywords = listOf(
        "top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right",
    )

    private fun isFontProperty(name: String) = name == "font" || name.startsWith("font-")

    /** Common properties, plus those of a child of Stack. */
    private val common = listOf(
        PropertyDef("width", PropertyKind.SIZE),
        PropertyDef("height", PropertyKind.SIZE),
        PropertyDef("min-width", PropertyKind.SIZE),
        PropertyDef("max-width", PropertyKind.SIZE),
        PropertyDef("min-height", PropertyKind.SIZE),
        PropertyDef("max-height", PropertyKind.SIZE),
        PropertyDef("flex", PropertyKind.FLEX),
        PropertyDef("grow", PropertyKind.NUMBER),
        PropertyDef("flex-grow", PropertyKind.NUMBER),
        PropertyDef("flex-shrink", PropertyKind.NUMBER),
        PropertyDef("flex-basis", PropertyKind.SIZE),
        PropertyDef("margin", PropertyKind.SPACING),
        PropertyDef("margin-top", PropertyKind.LENGTH),
        PropertyDef("margin-right", PropertyKind.LENGTH),
        PropertyDef("margin-bottom", PropertyKind.LENGTH),
        PropertyDef("margin-left", PropertyKind.LENGTH),
        PropertyDef("visible", PropertyKind.BOOL),
        PropertyDef("enabled", PropertyKind.BOOL),
        PropertyDef("zoom", PropertyKind.NUMBER),
        PropertyDef("font", PropertyKind.FONT),
        PropertyDef("font-name", PropertyKind.FONT_NAME),
        PropertyDef("font-size", PropertyKind.FONT_SIZE),
        PropertyDef("font-style", PropertyKind.ENUM, listOf("normal", "italic")),
        PropertyDef("font-weight", PropertyKind.ENUM, listOf("regular", "bold")),
        PropertyDef("color", PropertyKind.COLOR),
        PropertyDef("text-align", PropertyKind.ENUM, listOf("left", "center", "right")),
        PropertyDef("anchor", PropertyKind.ENUM, anchorKeywords),
        PropertyDef("x", PropertyKind.LENGTH),
        PropertyDef("y", PropertyKind.LENGTH),
        PropertyDef("tooltip", PropertyKind.TEXT),
        PropertyDef("markup", PropertyKind.BOOL),
    )

    /** Decoration of the containers, of Button and of Dialog. */
    private val decor = listOf(
        PropertyDef("padding", PropertyKind.SPACING),
        PropertyDef("padding-top", PropertyKind.LENGTH),
        PropertyDef("padding-right", PropertyKind.LENGTH),
        PropertyDef("padding-bottom", PropertyKind.LENGTH),
        PropertyDef("padding-left", PropertyKind.LENGTH),
        PropertyDef("background", PropertyKind.BACKGROUND),
        PropertyDef("background-color", PropertyKind.COLOR),
        PropertyDef("background-image", PropertyKind.BACKGROUND_IMAGE),
        PropertyDef("background-position", PropertyKind.BACKGROUND_POSITION, positions),
        PropertyDef("background-position-x", PropertyKind.BACKGROUND_POSITION, horizontalPositions),
        PropertyDef("background-position-y", PropertyKind.BACKGROUND_POSITION, verticalPositions),
        PropertyDef("background-size", PropertyKind.BACKGROUND_KEYWORDS, backgroundSizes),
        PropertyDef("background-repeat", PropertyKind.BACKGROUND_KEYWORDS, backgroundRepeats),
        PropertyDef("background-origin", PropertyKind.BACKGROUND_KEYWORDS, backgroundOrigins),
        PropertyDef("border", PropertyKind.BORDER),
        PropertyDef("border-top", PropertyKind.BORDER),
        PropertyDef("border-right", PropertyKind.BORDER),
        PropertyDef("border-bottom", PropertyKind.BORDER),
        PropertyDef("border-left", PropertyKind.BORDER),
        PropertyDef("rounding", PropertyKind.LENGTH),
    )

    private fun commonOnly(keep: (String) -> Boolean) = common.filter { keep(it.name) }
    private fun decorOnly(keep: (String) -> Boolean) = decor.filter { keep(it.name) }

    /** Frame of Combo, Slider and TextEdit: border, its sides and rounding. */
    private val controlFrame = decorOnly { it.startsWith("border") || it == "rounding" }

    /** Padding of a control. */
    private val controlPadding = decorOnly { it.startsWith("padding") }

    private fun isBackground(name: String) = name == "background" || name.startsWith("background-")

    /** Text group, inherited by the descendants. */
    private fun isTextProperty(name: String) = isFontProperty(name) || name == "color" || name == "text-align"

    private val box = listOf(
        PropertyDef("gap", PropertyKind.LENGTH),
        PropertyDef("align", PropertyKind.ENUM, listOf("start", "center", "end", "stretch")),
        PropertyDef("justify", PropertyKind.ENUM, listOf("start", "center", "end", "space-between")),
    )

    private val menuRow = commonOnly { isTextProperty(it) || it == "height" || it == "visible" || it == "enabled" } +
        decorOnly { it.startsWith("padding") || isBackground(it) || it == "rounding" }

    private val pointer = listOf("click", "right-click", "double-click")
    private val change = pointer + "change"

    /** The builtin types, in the order of the language. */
    val types: Map<String, WidgetType> = listOf(
        WidgetType("Row", "children from left to right", common + decor + box, pointer, pointerStates),
        WidgetType("Column", "children from top to bottom", common + decor + box, pointer, pointerStates),
        WidgetType("Stack", "stacked children", common + decor, pointer, pointerStates),
        WidgetType(
            "Grid",
            "cells of the same size",
            common + decor + listOf(
                PropertyDef("columns", PropertyKind.NUMBER),
                PropertyDef("cell-height", PropertyKind.LENGTH),
                PropertyDef("gap", PropertyKind.LENGTH),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Scroll",
            "scrolling area",
            common + decor + PropertyDef("direction", PropertyKind.ENUM, listOf("vertical", "horizontal", "both")),
            pointer,
            pointerStates,
        ),
        WidgetType("Spacer", "empty space", common, pointer, pointerStates),
        WidgetType(
            "Label",
            "text",
            common + listOf(
                PropertyDef("text", PropertyKind.TEXT),
                textDecoration,
                PropertyDef("letter-spacing", PropertyKind.NUMBER),
                PropertyDef("overflow", PropertyKind.ENUM, listOf("ellipsis", "clip")),
                PropertyDef("opacity", PropertyKind.NUMBER),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Icon",
            "registered vector icon",
            common + listOf(
                PropertyDef("icon", PropertyKind.ICON),
                PropertyDef("size", PropertyKind.LENGTH),
                PropertyDef("stroke", PropertyKind.NUMBER),
                PropertyDef("opacity", PropertyKind.NUMBER),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Image",
            "image in pixels, from a file or loaded by the host",
            common + listOf(
                PropertyDef("image", PropertyKind.IMAGE),
                PropertyDef("fit", PropertyKind.ENUM, listOf("contain", "cover", "fill")),
                PropertyDef("rounding", PropertyKind.LENGTH),
                PropertyDef("opacity", PropertyKind.NUMBER),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Separator",
            "horizontal or vertical line",
            common + listOf(
                PropertyDef("orientation", PropertyKind.ENUM, listOf("horizontal", "vertical")),
                PropertyDef("length", PropertyKind.LENGTH),
                PropertyDef("thickness", PropertyKind.LENGTH),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Button",
            "button, with text, icon or children",
            common + decor + listOf(
                PropertyDef("text", PropertyKind.TEXT),
                textDecoration,
                PropertyDef("icon", PropertyKind.ICON),
                PropertyDef("icon-size", PropertyKind.LENGTH),
                PropertyDef("gap", PropertyKind.LENGTH),
                PropertyDef("content-align", PropertyKind.ENUM, listOf("center", "left")),
            ),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "Toggle",
            "check box",
            common + controlPadding + listOf(
                PropertyDef("box-color", PropertyKind.COLOR),
                PropertyDef("text", PropertyKind.TEXT),
                textDecoration,
                PropertyDef("value", PropertyKind.BOOL),
            ),
            change,
            pointerStates + CHECKED,
        ),
        WidgetType(
            "Combo",
            "drop-down list",
            common + controlPadding + controlFrame + listOf(
                PropertyDef("items", PropertyKind.ANY),
                PropertyDef("value", PropertyKind.NUMBER),
            ),
            change,
            pointerStates,
        ),
        WidgetType(
            "Slider",
            "slider",
            common + controlPadding + controlFrame + listOf(
                PropertyDef("min", PropertyKind.NUMBER),
                PropertyDef("max", PropertyKind.NUMBER),
                PropertyDef("step", PropertyKind.NUMBER),
                PropertyDef("value", PropertyKind.NUMBER),
            ),
            change + "release",
            pointerStates,
        ),
        WidgetType(
            "TextEdit",
            "text input",
            common + controlPadding + decorOnly { isBackground(it) } + controlFrame + listOf(
                PropertyDef("multiline", PropertyKind.BOOL),
                PropertyDef("placeholder", PropertyKind.TEXT),
                PropertyDef("value", PropertyKind.TEXT),
            ),
            change + "submit",
            pointerStates + FOCUS,
        ),
        WidgetType(
            "Splitter",
            "line to drag to resize a node",
            common + PropertyDef("thickness", PropertyKind.LENGTH),
            change,
            pointerStates,
        ),
        WidgetType(
            "Tabs",
            "tabs, one page shown at a time",
            common + decor + listOf(
                PropertyDef("gap", PropertyKind.LENGTH),
                PropertyDef("value", PropertyKind.NUMBER),
            ),
            change,
            pointerStates,
        ),
        WidgetType(
            "Tab",
            "tab of a Tabs: its title and its page",
            listOf(PropertyDef("title", PropertyKind.TEXT)) +
                commonOnly {
                    isTextProperty(it) || it == "visible" || it == "enabled" || it == "tooltip" || it == "markup" ||
                        it == "min-width" || it == "max-width"
                } + decor,
            pointer,
            pointerStates + CHECKED,
        ),
        WidgetType(
            "Tree",
            "tree of TreeItem nodes",
            common + decor + PropertyDef("gap", PropertyKind.LENGTH),
            pointer,
            pointerStates,
        ),
        WidgetType(
            "TreeItem",
            "item of a Tree: its row and its sub-items",
            listOf(
                PropertyDef("text", PropertyKind.TEXT),
                PropertyDef("markup", PropertyKind.BOOL),
                textDecoration,
                PropertyDef("icon", PropertyKind.ICON),
                PropertyDef("icon-size", PropertyKind.LENGTH),
                PropertyDef("gap", PropertyKind.LENGTH),
                PropertyDef("open", PropertyKind.BOOL),
                PropertyDef("selected", PropertyKind.BOOL),
            ) + commonOnly {
                isTextProperty(it) || it == "visible" || it == "enabled" || it == "tooltip" || it.endsWith("height")
            } + decor,
            change,
            pointerStates + CHECKED,
        ),
        WidgetType(
            "Overlay",
            "modal overlay",
            commonOnly { it == "visible" || it == "enabled" || it == "zoom" || isTextProperty(it) } +
                decorOnly { isBackground(it) || it.startsWith("padding") },
            listOf("close"),
            noStates,
        ),
        WidgetType(
            "Dialog",
            "movable dialog box",
            listOf(
                PropertyDef("title", PropertyKind.TEXT),
                PropertyDef("title-background", PropertyKind.COLOR),
            ) + commonOnly { !it.startsWith("flex") && it != "grow" && !it.startsWith("margin") && it != "tooltip" && it != "markup" } + decor,
            listOf("close"),
            noStates,
        ),
        WidgetType(
            "ContextMenu",
            "menu opened by a click on its parent",
            listOf(
                PropertyDef("open-on", PropertyKind.ENUM, listOf("right-click", "click")),
                PropertyDef("open", PropertyKind.BOOL),
            ) + commonOnly { isTextProperty(it) || it == "min-width" || it == "max-width" } + decor,
            listOf("change"),
            noStates,
        ),
        WidgetType(
            "Menu",
            "item of a menu that opens a submenu",
            listOf(
                PropertyDef("text", PropertyKind.TEXT),
                PropertyDef("markup", PropertyKind.BOOL),
                textDecoration,
                PropertyDef("icon", PropertyKind.ICON),
            ) + menuRow,
            emptyList(),
            menuStates,
        ),
        WidgetType(
            "MenuItem",
            "choice of a menu",
            listOf(
                PropertyDef("text", PropertyKind.TEXT),
                PropertyDef("markup", PropertyKind.BOOL),
                textDecoration,
                PropertyDef("icon", PropertyKind.ICON),
                PropertyDef("shortcut", PropertyKind.TEXT),
                PropertyDef("checked", PropertyKind.BOOL),
            ) + menuRow,
            listOf("click"),
            menuStates + CHECKED,
        ),
        WidgetType(
            "Tooltip",
            "appearance of the tooltips, type style only",
            commonOnly { isTextProperty(it) || it.startsWith("min-") || it.startsWith("max-") } +
                PropertyDef("letter-spacing", PropertyKind.NUMBER) + decor,
            emptyList(),
            noStates,
        ),
    ).associateBy { it.name }

    /** Every builtin property, with the definition of the first type that has it. */
    val allProperties: Map<String, PropertyDef> = types.values
        .flatMap { it.properties }
        .distinctBy { it.name }
        .sortedBy { it.name }
        .associateBy { it.name }

    /**
     * Definition of the property [name] when all the types that have it agree on its kind and its
     * keywords (`value` is a boolean, a number or a text according to the type: null).
     */
    fun commonDefinition(name: String): PropertyDef? {
        val definitions = types.values.mapNotNull { it.property(name) }.distinct()

        return definitions.singleOrNull()
    }

    /** Types that accept the property [name]. */
    fun typesWithProperty(name: String): List<String> = types.values.filter { it.property(name) != null }.map { it.name }
}
