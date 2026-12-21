import QtQuick
import QtQuick3D

Node {
    id: aircraft
    required property var modelData
    required property var terrain
    required property var aircraftMesh
    required property real markerSize
    objectName: "terrainFlight_" + modelData.hex
    readonly property var location: terrain.generationCount > 0
        ? terrain.flightPosition(modelData.latitude, modelData.longitude, modelData.altitude)
        : { visible: false }
    visible: location.visible
    position: location.position || Qt.vector3d(0, 0, 0)
    eulerRotation.y: -Number(modelData.heading || 0)
    scale: Qt.vector3d(markerSize / 100, markerSize / 100, markerSize / 100)

    Model {
        objectName: "aircraftAirliner"
        geometry: aircraft.aircraftMesh
        materials: PrincipledMaterial {
            baseColor: "white"
            vertexColorsEnabled: true
            roughness: 0.65
            metalness: 0.08
            cullMode: Material.NoCulling
        }
    }
}
