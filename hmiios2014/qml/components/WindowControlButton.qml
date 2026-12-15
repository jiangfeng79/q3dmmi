import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Basic.ToolButton {
    id: control
    required property var theme
    property color hoverColor: theme.controlColor
    property color hoverTextColor: theme.textColor

    Layout.preferredWidth: 42
    Layout.fillHeight: true
    palette.buttonText: hovered ? hoverTextColor : theme.textColor

    background: Rectangle {
        color: control.hovered ? control.hoverColor : "transparent"
        radius: 3
    }
}
