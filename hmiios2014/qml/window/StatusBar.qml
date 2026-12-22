import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: statusBar
    required property var theme
    required property int renderFps
    objectName: "renderFpsStatus"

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
            objectName: "renderFpsLabel"
            text: qsTr("Render FPS: %1").arg(statusBar.renderFps >= 0 ? statusBar.renderFps : "--")
            color: statusBar.theme.textColor
        }
    }
}
