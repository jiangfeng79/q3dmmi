import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedFrame {
    id: panel
    property string selectedServiceNo: ""

    function formatArrival(estimatedArrival) {
        if (!estimatedArrival)
            return "-"

        const date = new Date(estimatedArrival)
        if (isNaN(date.getTime()))
            return estimatedArrival

        const time = Qt.formatDateTime(date, "HH:mm")
        const minutes = Math.ceil((date.getTime() - Date.now()) / 60000)
        if (minutes < 0)
            return time + " (" + qsTr("now") + ")"
        return time + " (" + qsTr("in %1 min").arg(minutes) + ")"
    }

    visible: busInfo.arrivals.length > 0
    Layout.fillWidth: true
    Layout.preferredHeight: visible ? 190 : 0

    ColumnLayout {
        id: arrivalsTable
        anchors.fill: parent
        anchors.margins: 8
        spacing: 4
        readonly property real serviceColumnWidth: 70
        readonly property real columnSpacing: 8
        readonly property real scrollbarWidth: 18
        readonly property real minimumTimeColumnWidth: 128
        readonly property real minimumTableWidth:
            serviceColumnWidth + scrollbarWidth + minimumTimeColumnWidth * 3 + columnSpacing * 3
        readonly property real timeColumnWidth:
            Math.max(minimumTimeColumnWidth,
                     (arrivalListView.contentWidth - scrollbarWidth - serviceColumnWidth - columnSpacing * 3) / 3)

        Label {
            text: busInfo.currentStopCode.length > 0
                  ? qsTr("Bus Arrival Times - Stop %1").arg(busInfo.currentStopCode)
                  : qsTr("Bus Arrival Times")
            font.bold: true
        }

        Item {
            id: arrivalHeaderViewport
            Layout.fillWidth: true
            Layout.rightMargin: arrivalsTable.scrollbarWidth
            implicitHeight: arrivalHeaderRow.implicitHeight
            clip: true

            RowLayout {
                id: arrivalHeaderRow
                x: -arrivalListView.contentX
                width: arrivalListView.contentWidth - arrivalsTable.scrollbarWidth
                spacing: arrivalsTable.columnSpacing

                Label {
                    objectName: "arrivalHeaderService"
                    text: qsTr("Service")
                    Layout.preferredWidth: arrivalsTable.serviceColumnWidth
                    Layout.minimumWidth: arrivalsTable.serviceColumnWidth
                    Layout.maximumWidth: arrivalsTable.serviceColumnWidth
                    font.bold: true
                }
                Label {
                    objectName: "arrivalHeaderFirst"
                    text: qsTr("1st Bus")
                    Layout.fillWidth: true
                    Layout.preferredWidth: arrivalsTable.timeColumnWidth
                    Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                    Layout.maximumWidth: arrivalsTable.timeColumnWidth
                    font.bold: true
                }
                Label {
                    objectName: "arrivalHeaderSecond"
                    text: qsTr("2nd Bus")
                    Layout.fillWidth: true
                    Layout.preferredWidth: arrivalsTable.timeColumnWidth
                    Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                    Layout.maximumWidth: arrivalsTable.timeColumnWidth
                    font.bold: true
                }
                Label {
                    objectName: "arrivalHeaderThird"
                    text: qsTr("3rd Bus")
                    Layout.fillWidth: true
                    Layout.preferredWidth: arrivalsTable.timeColumnWidth
                    Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                    Layout.maximumWidth: arrivalsTable.timeColumnWidth
                    font.bold: true
                }
            }
        }

        Item {
            id: arrivalViewport
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: arrivalListView
                objectName: "arrivalListView"
                anchors.fill: parent
                clip: true
                spacing: 2
                model: busInfo.arrivals
                flickableDirection: Flickable.HorizontalAndVerticalFlick
                contentWidth: Math.max(width, arrivalsTable.minimumTableWidth)
                bottomMargin: horizontalScrollBar.visible ? arrivalsTable.scrollbarWidth : 0

                ScrollBar.vertical: ThemedScrollBar {
                    objectName: "arrivalVerticalScrollBar"
                    theme: panel.theme
                    flickable: arrivalListView
                    scrollStep: 24
                    parent: arrivalViewport
                    z: 1
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    anchors.bottomMargin: arrivalListView.bottomMargin
                }

                ScrollBar.horizontal: ThemedScrollBar {
                    id: horizontalScrollBar
                    objectName: "arrivalHorizontalScrollBar"
                    theme: panel.theme
                    flickable: arrivalListView
                    scrollStep: arrivalsTable.timeColumnWidth + arrivalsTable.columnSpacing
                    policy: arrivalListView.contentWidth > arrivalListView.width
                            ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                    parent: arrivalViewport
                    z: 1
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.rightMargin: arrivalsTable.scrollbarWidth
                }

                delegate: Item {
                    id: arrivalRow
                    objectName: "arrivalDataRow"
                    required property var modelData
                    readonly property bool selected:
                        panel.selectedServiceNo === modelData.serviceNo
                    width: arrivalListView.contentWidth - arrivalsTable.scrollbarWidth
                    height: rowLayout.implicitHeight

                    Rectangle {
                        anchors.fill: parent
                        color: arrivalRow.selected ? panel.theme.highlightColor : "transparent"
                    }

                    TapHandler {
                        onTapped: panel.selectedServiceNo = arrivalRow.modelData.serviceNo
                    }

                    RowLayout {
                        id: rowLayout
                        anchors.fill: parent
                        spacing: arrivalsTable.columnSpacing

                        Label {
                            objectName: "arrivalDataService"
                            text: arrivalRow.modelData.serviceNo
                            color: arrivalRow.selected ? panel.theme.highlightedTextColor : panel.theme.textColor
                            Layout.preferredWidth: arrivalsTable.serviceColumnWidth
                            Layout.minimumWidth: arrivalsTable.serviceColumnWidth
                            Layout.maximumWidth: arrivalsTable.serviceColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataFirst"
                            text: panel.formatArrival(arrivalRow.modelData.nextBus.estimatedArrival)
                            color: arrivalRow.selected ? panel.theme.highlightedTextColor : panel.theme.textColor
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataSecond"
                            text: panel.formatArrival(arrivalRow.modelData.nextBus2.estimatedArrival)
                            color: arrivalRow.selected ? panel.theme.highlightedTextColor : panel.theme.textColor
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataThird"
                            text: panel.formatArrival(arrivalRow.modelData.nextBus3.estimatedArrival)
                            color: arrivalRow.selected ? panel.theme.highlightedTextColor : panel.theme.textColor
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: arrivalsTable.minimumTimeColumnWidth
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                    }
                }
            }
        }
    }
}
