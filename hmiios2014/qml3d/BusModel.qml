import QtQuick
import QtQuick3D

Node {
    id: bus
    required property var modelData
    required property var terrain
    required property real markerSize
    required property color bodyColor
    objectName: "terrainBus_" + modelData.id
    readonly property var location: terrain.generationCount > 0 ? terrain.groundPosition(modelData.latitude, modelData.longitude) : {
        visible: false
    }
    visible: location.visible
    position: location.position ? location.position.plus(Qt.vector3d(0, 2, 0)) : Qt.vector3d(0, 0, 0)
    eulerRotation.y: -modelData.heading * 180 / Math.PI
    scale: Qt.vector3d(markerSize / 12, markerSize / 12, markerSize / 12)

    Model {
        objectName: "busBody"
        source: "#Cube"
        y: 2
        scale: Qt.vector3d(0.03, 0.028, 0.12)
        materials: PrincipledMaterial {
            baseColor: bus.bodyColor
            alphaMode: PrincipledMaterial.Blend
            roughness: 0.65
        }
    }
    Model {
        source: "#Cube"
        y: 2.6
        scale: Qt.vector3d(0.0302, 0.012, 0.105)
        materials: PrincipledMaterial {
            baseColor: "#162d43"
            roughness: 0.3
        }
    }
    Model {
        source: "#Cube"
        position: Qt.vector3d(0, 2.6, -6.01)
        scale: Qt.vector3d(0.028, 0.012, 0.0002)
        materials: PrincipledMaterial {
            baseColor: "#162d43"
            roughness: 0.3
        }
    }
    Model {
        source: "#Cube"
        y: 3.45
        scale: Qt.vector3d(0.03, 0.001, 0.12)
        materials: PrincipledMaterial {
            baseColor: "#e6edf3"
        }
    }
    Repeater3D {
        model: [Qt.vector3d(-1.5, 0.55, -3.8), Qt.vector3d(1.5, 0.55, -3.8), Qt.vector3d(-1.5, 0.55, 3.8), Qt.vector3d(1.5, 0.55, 3.8)]
        delegate: Model {
            required property var modelData
            source: "#Cylinder"
            position: modelData
            eulerRotation.z: 90
            scale: Qt.vector3d(0.011, 0.003, 0.011)
            materials: PrincipledMaterial {
                baseColor: "#15191e"
                roughness: 0.9
            }
        }
    }
    Model {
        source: "#Cube"
        position: Qt.vector3d(0, 1, -6.02)
        scale: Qt.vector3d(0.024, 0.003, 0.0002)
        materials: PrincipledMaterial {
            baseColor: "#fff2c7"
            lighting: PrincipledMaterial.NoLighting
        }
    }
    Model {
        source: "#Cube"
        position: Qt.vector3d(0, 1, 6.01)
        scale: Qt.vector3d(0.024, 0.003, 0.0002)
        materials: PrincipledMaterial {
            baseColor: "#e74c3c"
            lighting: PrincipledMaterial.NoLighting
        }
    }
}
