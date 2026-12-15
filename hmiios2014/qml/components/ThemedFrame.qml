import QtQuick
import QtQuick.Controls

Frame {
    required property var theme

    palette {
        window: theme.surfaceColor
        windowText: theme.textColor
        base: theme.panelColor
        alternateBase: theme.surfaceColor
        text: theme.textColor
        button: theme.controlColor
        buttonText: theme.textColor
        highlight: theme.highlightColor
        highlightedText: theme.highlightedTextColor
    }
}
