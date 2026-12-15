import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedFrame {
    id: panel
    objectName: "mapFilterPanel"
    property var filters: [
        { key: "land", label: qsTr("Land") },
        { key: "waterArea", label: qsTr("Water Area") },
        { key: "landUsage", label: qsTr("Land Usage") },
        { key: "buildings", label: qsTr("Buildings") },
        { key: "places", label: qsTr("Places") },
        { key: "motorWays", label: qsTr("Motor Ways") },
        { key: "railways", label: qsTr("Railways") },
        { key: "mainRoads", label: qsTr("Main Roads") },
        { key: "minorRoads", label: qsTr("Minor Roads") },
        { key: "airWays", label: qsTr("Aero Ways") },
        { key: "amenities", label: qsTr("Amenities") },
        { key: "manMade", label: qsTr("Man Made") },
        { key: "flights", label: qsTr("Flights") },
        { key: "busRoutes", label: qsTr("Bus Routes") },
        { key: "busTracks", label: qsTr("Bus Tracks") }
    ]

    Layout.preferredWidth: 210
    Layout.fillHeight: true
    padding: 0

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8

        Label {
            text: qsTr("Map Filter")
            font.bold: true
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 2

                Repeater {
                    model: panel.filters

                    delegate: CheckBox {
                        required property var modelData
                        Layout.fillWidth: true
                        leftPadding: 4
                        implicitHeight: 24
                        topPadding: 0
                        bottomPadding: 0
                        text: modelData.label
                        tristate: true
                        checkState: {
                            const mask = mapViewModel.displayMask
                            return controller.displayGroupState(modelData.key)
                        }
                        onClicked: controller.setDisplayGroup(modelData.key, checkState)
                    }
                }
            }
        }
    }
}
