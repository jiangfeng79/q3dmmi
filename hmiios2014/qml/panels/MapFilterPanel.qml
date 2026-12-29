import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedFrame {
    id: panel
    objectName: "mapFilterPanel"
    property var filters: [
        {
            key: "land",
            label: qsTr("Land")
        },
        {
            key: "waterArea",
            label: qsTr("Water Area")
        },
        {
            key: "landUsage",
            label: qsTr("Land Usage")
        },
        {
            key: "buildings",
            label: qsTr("Buildings")
        },
        {
            key: "places",
            label: qsTr("Places")
        },
        {
            key: "motorWays",
            label: qsTr("Motor Ways")
        },
        {
            key: "railways",
            label: qsTr("Railways")
        },
        {
            key: "mainRoads",
            label: qsTr("Main Roads")
        },
        {
            key: "minorRoads",
            label: qsTr("Minor Roads")
        },
        {
            key: "airWays",
            label: qsTr("Aero Ways")
        },
        {
            key: "amenities",
            label: qsTr("Amenities")
        },
        {
            key: "manMade",
            label: qsTr("Man Made")
        },
        {
            key: "flights",
            label: qsTr("Flights")
        },
        {
            key: "busRoutes",
            label: qsTr("Bus Routes")
        },
        {
            key: "busTracks",
            label: qsTr("Bus Tracks")
        }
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
            id: filterScrollView
            objectName: "mapFilterScrollView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            rightPadding: filterVerticalScrollBar.visible ? filterVerticalScrollBar.width : 0
            bottomPadding: filterHorizontalScrollBar.visible ? filterHorizontalScrollBar.height : 0

            ColumnLayout {
                width: Math.max(parent.width, filterScrollView.availableWidth)
                spacing: 2

                Repeater {
                    model: panel.filters

                    delegate: CheckBox {
                        required property var modelData
                        objectName: "mapFilterCheckBox_" + modelData.key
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

            ScrollBar.vertical: ThemedScrollBar {
                id: filterVerticalScrollBar
                objectName: "mapFilterScrollBar"
                theme: panel.theme
                flickable: filterScrollView.contentItem
                scrollStep: 26
                policy: flickable.contentHeight > flickable.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.bottomMargin: filterScrollView.bottomPadding
            }

            ScrollBar.horizontal: ThemedScrollBar {
                id: filterHorizontalScrollBar
                objectName: "mapFilterHorizontalScrollBar"
                theme: panel.theme
                flickable: filterScrollView.contentItem
                scrollStep: 26
                policy: flickable.contentWidth > flickable.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: filterScrollView.rightPadding
            }
        }
    }
}
