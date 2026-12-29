import QtQuick
import QtQuick.Layouts

Item {
    default property alias actions: actionRow.data

    implicitWidth: actionRow.implicitWidth + 24
    implicitHeight: actionRow.implicitHeight + 24

    RowLayout {
        id: actionRow
        anchors.fill: parent
        anchors.margins: 12
        spacing: 12

        Item {
            Layout.fillWidth: true
        }
    }
}
