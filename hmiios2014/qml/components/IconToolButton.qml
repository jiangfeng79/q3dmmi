import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Basic.ToolButton {
    id: control
    required property var theme
    property string tip

    Layout.fillWidth: true
    Layout.preferredHeight: 42
    display: AbstractButton.IconOnly
    icon.width: 24
    icon.height: 24
    icon.color: checked ? theme.highlightedTextColor : theme.textColor
    ToolTip.visible: hovered
    ToolTip.text: tip
    Accessible.name: tip

    background: Rectangle {
        color: control.checked ? control.theme.highlightColor
                               : control.hovered ? control.theme.controlColor : "transparent"
        radius: 4
    }
}
