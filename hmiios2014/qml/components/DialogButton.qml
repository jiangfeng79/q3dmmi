import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.Button {
    id: control
    required property var theme
    property int minimumButtonWidth: 112
    property int minimumButtonHeight: 40

    padding: 10
    leftPadding: 16
    rightPadding: 16
    topPadding: 10
    bottomPadding: 10

    contentItem: Text {
        text: control.text
        font: control.font
        color: control.theme.textColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        implicitWidth: control.minimumButtonWidth
        implicitHeight: control.minimumButtonHeight
        color: control.down ? control.theme.highlightColor
                            : control.hovered ? control.theme.hoverColor : control.theme.controlColor
        border.color: control.theme.borderColor
        radius: 3
    }
}
