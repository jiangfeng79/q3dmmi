import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic

// Land-use type sub-filter shared by the 2D map and the 3D terrain; both use the same saved choices.
Rectangle {
    id: legend

    required property var theme
    // "map" or "terrain"; prefixes the object names.
    required property string namePrefix
    property var types: []
    property var hiddenTypes: configuredHiddenTypes
    readonly property var configuredHiddenTypes: {
        const value = appConfig.values["display.landUsageHiddenTypes"]
        try {
            const saved = JSON.parse(value)
            if (!Array.isArray(saved) || saved.some(type => typeof type !== "string" || type.trim().length === 0))
                throw new Error("expected an array of nonempty type names")
            return saved
        } catch (error) {
            console.warn("Invalid saved land-use filter:", error)
            controller.setStatusMessage(qsTr("Invalid saved land-use filter; all types are shown"))
            return []
        }
    }

    function saveTypeVisibility(type, visible) {
        const hidden = []
        for (const existing of hiddenTypes) {
            if (existing !== type)
                hidden.push(existing)
        }
        if (!visible)
            hidden.push(type)
        hidden.sort()
        if (!appConfig.setValue("display", "landUsageHiddenTypes", JSON.stringify(hidden))) {
            console.warn("Unable to save land-use filter")
            controller.setStatusMessage(qsTr("Unable to save the land-use filter"))
            return false
        }
        return true
    }

    objectName: namePrefix + "LandUseLegend"
    width: 176
    color: "#d90b1728"
    radius: 5
    border.color: "#805b8def"
    clip: true

    Column {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 5

        Label {
            text: qsTr("Land Usage")
            color: "#e6edf3"
            font.bold: true
        }

        ScrollView {
            id: scrollView
            objectName: legend.namePrefix + "LandUseLegendScrollView"
            width: parent.width
            height: parent.height - 25
            clip: true
            contentWidth: availableWidth
            contentHeight: items.implicitHeight
            rightPadding: scrollBar.visible ? scrollBar.width : 0

            Column {
                id: items
                objectName: legend.namePrefix + "LandUseLegendItems"
                width: scrollView.availableWidth
                spacing: 3

                Repeater {
                    model: legend.types
                    delegate: Basic.CheckBox {
                        required property var modelData
                        objectName: legend.namePrefix + "LandUseType_" + modelData.type
                        width: items.width
                        height: 20
                        padding: 0
                        text: modelData.type
                        checked: legend.hiddenTypes.indexOf(modelData.type) === -1
                        onToggled: {
                            if (!legend.saveTypeVisibility(modelData.type, checked))
                                checked = Qt.binding(() => legend.hiddenTypes.indexOf(modelData.type) === -1)
                        }

                        indicator: Rectangle {
                            width: 14
                            height: 14
                            y: (parent.height - height) / 2
                            radius: 2
                            color: parent.checked ? legend.theme.highlightColor : "transparent"
                            border.color: "#e6edf3"
                            Text {
                                anchors.centerIn: parent
                                text: "\u2713"
                                visible: parent.parent.checked
                                color: legend.theme.highlightedTextColor
                                font.pixelSize: 12
                            }
                        }
                        contentItem: Row {
                            leftPadding: 20
                            spacing: 6
                            Rectangle {
                                width: 10
                                height: 10
                                radius: 2
                                color: modelData.color
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: modelData.type
                                color: "#e6edf3"
                                font.pixelSize: 11
                            }
                        }
                    }
                }
            }

            ScrollBar.vertical: ThemedScrollBar {
                id: scrollBar
                objectName: legend.namePrefix + "LandUseLegendScrollBar"
                theme: legend.theme
                flickable: scrollView.contentItem
                scrollStep: 26
                policy: flickable.contentHeight > flickable.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right

                background: Rectangle {
                    color: legend.theme.panelColor
                    radius: 3
                }
            }
        }
    }
}
