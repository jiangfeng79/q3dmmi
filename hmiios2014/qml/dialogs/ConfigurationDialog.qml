import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedDialog {
    id: dialog
    objectName: "configurationDialog"
    property string errorText: ""
    readonly property var configurationKeys: Object.keys(appConfig.values).sort()

    title: qsTr("Configuration Database")
    width: 640
    height: 560
    onAboutToShow: errorText = ""

    contentItem: ColumnLayout {
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.preferredWidth: 240
                text: qsTr("Setting")
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Value")
                font.bold: true
            }
        }

        ListView {
            id: configurationListView
            readonly property real rowHeight: 28
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: dialog.configurationKeys

            delegate: RowLayout {
                required property string modelData
                property string configKey: modelData
                width: configurationListView.width - 18
                height: configurationListView.rowHeight

                Label {
                    Layout.preferredWidth: 240
                    text: configKey
                    elide: Text.ElideRight
                }
                TextField {
                    id: configurationValueInput
                    objectName: "configurationField_" + configKey.replace(".", "_")
                    Layout.fillWidth: true
                    Layout.preferredHeight: 24
                    topPadding: 2
                    bottomPadding: 2
                    selectByMouse: true
                    text: String(appConfig.values[configKey])
                    onEditingFinished: {
                        const parts = configKey.split(".")
                        if (!appConfig.setValue(parts[0], parts.slice(1).join("."), text.trim())) {
                            dialog.errorText = qsTr("Invalid configuration value for %1").arg(configKey)
                            text = String(appConfig.values[configKey])
                        } else {
                            dialog.errorText = ""
                        }
                    }
                    Connections {
                        target: appConfig
                        function onValuesChanged() {
                            if (!configurationValueInput.activeFocus)
                                configurationValueInput.text = String(appConfig.values[configKey])
                        }
                    }
                }
            }

            ScrollBar.vertical: ThemedScrollBar {
                objectName: "configurationScrollBar"
                theme: dialog.theme
            }

            ScrollArrowButton {
                objectName: "configurationScrollUpButton"
                parent: configurationListView
                anchors.top: parent.top
                anchors.right: parent.right
                theme: dialog.theme
                glyph: "\u25B2"
                enabled: configurationListView.contentY > 0
                onClicked: configurationListView.contentY =
                               Math.max(0, configurationListView.contentY - configurationListView.rowHeight)
            }

            ScrollArrowButton {
                objectName: "configurationScrollDownButton"
                parent: configurationListView
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                theme: dialog.theme
                glyph: "\u25BC"
                enabled: configurationListView.contentY < configurationListView.contentHeight - configurationListView.height
                onClicked: configurationListView.contentY =
                               Math.min(configurationListView.contentHeight - configurationListView.height,
                                        configurationListView.contentY + configurationListView.rowHeight)
            }
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.errorText.length > 0
            color: dialog.theme.errorColor
            text: dialog.errorText
            wrapMode: Text.Wrap
        }
    }

    footer: DialogFooter {
        DialogButton {
            objectName: "closeConfigurationButton"
            theme: dialog.theme
            text: qsTr("Close")
            onClicked: dialog.close()
        }
    }
}
