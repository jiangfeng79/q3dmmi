import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.ScrollBar {
    id: control
    required property var theme

    implicitWidth: 18
    anchors.topMargin: 18
    anchors.bottomMargin: 18

    background: Rectangle {
        color: "transparent"
        border.width: 0
    }
    contentItem: Rectangle {
        implicitWidth: 8
        implicitHeight: 8
        radius: width / 2
        color: control.pressed ? control.theme.scrollbarPressedColor
              : control.hovered ? control.theme.scrollbarHoveredColor : control.theme.scrollbarThumbColor
    }
}
