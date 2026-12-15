import QtQuick
import QtQuick.Controls

Dialog {
    required property var theme

    modal: true
    standardButtons: Dialog.NoButton
    anchors.centerIn: parent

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
