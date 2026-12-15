import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedFrame {
    id: panel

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
    padding: 6

    ColumnLayout {
        id: arrivalsTable
        anchors.fill: parent
        spacing: 4
        readonly property real serviceColumnWidth: 70
        readonly property real columnSpacing: 8
        readonly property real timeColumnWidth:
            Math.max(0, (width - serviceColumnWidth - columnSpacing * 3) / 3)

        Label {
            text: busInfo.currentStopCode.length > 0
                  ? qsTr("Bus Arrival Times - Stop %1").arg(busInfo.currentStopCode)
                  : qsTr("Bus Arrival Times")
            font.bold: true
        }

        RowLayout {
            objectName: "arrivalHeaderRow"
            Layout.fillWidth: true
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
                Layout.minimumWidth: 0
                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                font.bold: true
            }
            Label {
                objectName: "arrivalHeaderSecond"
                text: qsTr("2nd Bus")
                Layout.fillWidth: true
                Layout.preferredWidth: arrivalsTable.timeColumnWidth
                Layout.minimumWidth: 0
                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                font.bold: true
            }
            Label {
                objectName: "arrivalHeaderThird"
                text: qsTr("3rd Bus")
                Layout.fillWidth: true
                Layout.preferredWidth: arrivalsTable.timeColumnWidth
                Layout.minimumWidth: 0
                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                font.bold: true
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 2

                Repeater {
                    model: busInfo.arrivals

                    delegate: RowLayout {
                        objectName: "arrivalDataRow"
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: arrivalsTable.columnSpacing
                        Label {
                            objectName: "arrivalDataService"
                            text: modelData.serviceNo
                            Layout.preferredWidth: arrivalsTable.serviceColumnWidth
                            Layout.minimumWidth: arrivalsTable.serviceColumnWidth
                            Layout.maximumWidth: arrivalsTable.serviceColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataFirst"
                            text: panel.formatArrival(modelData.nextBus.estimatedArrival)
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: 0
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataSecond"
                            text: panel.formatArrival(modelData.nextBus2.estimatedArrival)
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: 0
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                        Label {
                            objectName: "arrivalDataThird"
                            text: panel.formatArrival(modelData.nextBus3.estimatedArrival)
                            Layout.fillWidth: true
                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                            Layout.minimumWidth: 0
                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                        }
                    }
                }
            }
        }
    }
}
