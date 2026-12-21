import QtQuick
import QtQuick.Controls

Label {
    id: label
    required property var viewport
    required property vector3d worldPosition
    required property bool markerVisible
    property real verticalOffset: -implicitHeight / 2
    readonly property vector3d screenPosition: viewport.projectPoint(worldPosition)
    x: screenPosition.x + 10
    y: screenPosition.y + verticalOffset
    visible: markerVisible && text.length > 0
        && isFinite(screenPosition.x) && isFinite(screenPosition.y) && isFinite(screenPosition.z)
        && screenPosition.z >= 0 && screenPosition.z <= viewport.farPlane - viewport.nearPlane
        && screenPosition.x >= 0 && screenPosition.x < parent.width
        && screenPosition.y >= 0 && screenPosition.y < parent.height
    color: "white"
    font.pixelSize: 12
    style: Text.Outline
    styleColor: "#071327"
}
