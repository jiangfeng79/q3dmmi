import QtQuick

QtObject {
    objectName: "appTheme"
    property string currentTheme: "dark"

    readonly property var darkPalette: ({
            surfaceColor: "#202a33",
            panelColor: "#101820",
            controlColor: "#283541",
            textColor: "#e6edf3",
            highlightColor: "#2878b5",
            highlightedTextColor: "#ffffff",
            hoverColor: "#354652",
            errorColor: "#ff9b9b",
            borderColor: "#52616d",
            closeHoverColor: "#c42b1c",
            scrollbarPressedColor: "#bdc9d2",
            scrollbarHoveredColor: "#8c9aa5",
            scrollbarThumbColor: "#657481"
        })

    readonly property var lightPalette: ({
            surfaceColor: "#f1f3f5",
            panelColor: "#ffffff",
            controlColor: "#e2e8ee",
            textColor: "#1d2730",
            highlightColor: "#005fcc",
            highlightedTextColor: "#ffffff",
            hoverColor: "#d5dde5",
            errorColor: "#a61b1b",
            borderColor: "#7f8c97",
            closeHoverColor: "#b42318",
            scrollbarPressedColor: "#34414a",
            scrollbarHoveredColor: "#53616d",
            scrollbarThumbColor: "#7a8792"
        })

    readonly property var highContrastPalette: ({
            surfaceColor: "#000000",
            panelColor: "#000000",
            controlColor: "#1a1a1a",
            textColor: "#ffffff",
            highlightColor: "#ffff00",
            highlightedTextColor: "#000000",
            hoverColor: "#333333",
            errorColor: "#ff8080",
            borderColor: "#ffffff",
            closeHoverColor: "#ff0000",
            scrollbarPressedColor: "#ffff00",
            scrollbarHoveredColor: "#ffffff",
            scrollbarThumbColor: "#b3b3b3"
        })

    readonly property var colors: currentTheme === "light" ? lightPalette : currentTheme === "highContrast" ? highContrastPalette : darkPalette
    readonly property color surfaceColor: colors.surfaceColor
    readonly property color panelColor: colors.panelColor
    readonly property color controlColor: colors.controlColor
    readonly property color textColor: colors.textColor
    readonly property color highlightColor: colors.highlightColor
    readonly property color highlightedTextColor: colors.highlightedTextColor
    readonly property color hoverColor: colors.hoverColor
    readonly property color errorColor: colors.errorColor
    readonly property color borderColor: colors.borderColor
    readonly property color closeHoverColor: colors.closeHoverColor
    readonly property color scrollbarPressedColor: colors.scrollbarPressedColor
    readonly property color scrollbarHoveredColor: colors.scrollbarHoveredColor
    readonly property color scrollbarThumbColor: colors.scrollbarThumbColor
}
