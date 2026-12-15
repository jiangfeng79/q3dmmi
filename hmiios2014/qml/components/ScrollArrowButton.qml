import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.Button {
    id: control
    required property var theme
    property string glyph

    width: 18
    height: 18
    padding: 0
    z: 2

    contentItem: Text {
        text: control.glyph
        color: control.theme.textColor
        opacity: control.enabled ? 1 : 0.6
        font.pixelSize: 10
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        color: control.down ? control.theme.highlightColor
              : control.hovered ? control.theme.controlColor : "transparent"
        border.color: control.hovered ? control.theme.borderColor : "transparent"
        radius: 2
    }
}
