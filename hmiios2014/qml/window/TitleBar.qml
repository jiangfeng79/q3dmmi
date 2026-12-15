import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Rectangle {
    id: titleBar
    objectName: "customTitleBar"
    required property var theme

    visible: !controller.fullscreen
    Layout.fillWidth: true
    Layout.preferredHeight: 40
    color: theme.panelColor

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: 6
        anchors.bottomMargin: 6
        anchors.leftMargin: 12
        anchors.rightMargin: 6
        spacing: 4

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Label {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "HMIIOS"
                color: titleBar.theme.textColor
                font.bold: true
            }

            MouseArea {
                anchors.fill: parent
                onPressed: controller.startWindowMove()
                onDoubleClicked: controller.toggleMaximized()
            }
        }

        WindowControlButton {
            objectName: "minimizeWindowButton"
            theme: titleBar.theme
            text: "\u2212"
            onClicked: controller.minimizeWindow()
        }

        WindowControlButton {
            objectName: "maximizeWindowButton"
            theme: titleBar.theme
            text: controller.maximized ? "\u2750" : "\u25A1"
            onClicked: controller.toggleMaximized()
        }

        WindowControlButton {
            objectName: "closeWindowButton"
            theme: titleBar.theme
            text: "\u00D7"
            hoverColor: titleBar.theme.closeHoverColor
            hoverTextColor: titleBar.theme.highlightedTextColor
            onClicked: controller.exitApplication()
        }
    }
}
