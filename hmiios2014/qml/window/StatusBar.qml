import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: statusBar
    required property var theme

    Layout.fillWidth: true
    height: 28
    color: theme.surfaceColor

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10

        Label {
            Layout.fillWidth: true
            text: controller.statusMessage
            color: statusBar.theme.textColor
            elide: Text.ElideRight
        }
        Label {
            text: qsTr("Render FPS: %1").arg(controller.fps)
            color: statusBar.theme.textColor
        }
    }
}
