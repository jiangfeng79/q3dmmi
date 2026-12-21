import QtQuick
import QtQuick.Controls
import QtQuick3D
import HMIIOS.Terrain 1.0

Item {
    id: root
    objectName: "terrainPreview"
    property real cameraYaw: 35
    property real cameraPitch: 40
    property real zoomScale: 1
    property vector3d panOffset: Qt.vector3d(0, 0, 0)
    property bool perspective: false
    property bool wireframe: false
    property real waterTime: 0
    property real seaOpacity: 0.92
    property real inlandWaterOpacity: 0.78
    property var pickedLocation: null
    // JavaScript bitwise operators truncate the 64-bit display mask.
    readonly property bool busTracksEnabled: Math.floor(mapViewModel.displayMask / 274877906944) % 2 !== 0
    readonly property bool busLabelsEnabled: Math.floor(mapViewModel.displayMask / 549755813888) % 2 !== 0
    readonly property var trackedBuses: {
        const vehicles = []
        const arrivals = busInfo ? busInfo.arrivals : []
        for (const service of arrivals) {
            for (const slot of ["nextBus", "nextBus2", "nextBus3"]) {
                const bus = service[slot]
                if (!bus || bus.latitude === undefined || bus.longitude === undefined
                    || (Number(bus.latitude) === 0 && Number(bus.longitude) === 0))
                    continue
                vehicles.push({
                    id: service.serviceNo + "_" + slot,
                    latitude: Number(bus.latitude),
                    longitude: Number(bus.longitude),
                    heading: Number(bus.heading || 0),
                    label: controller.terrainBusLabel(service.serviceNo,
                        slot === "nextBus" ? "Next" : slot === "nextBus2" ? "2nd" : "3rd", bus)
                })
            }
        }
        return vehicles
    }
    signal terrainError(string message)
    readonly property string terrainGenerationError: terrain.errorString
    readonly property var terrainGeometry: terrain
    readonly property real frameRadius: Math.max(1, terrain.terrainRadius)
    readonly property real fitDistance: frameRadius / Math.sin(22.5 * Math.PI / 180)
                                       / Math.min(1, Math.max(1, sceneView.width) / Math.max(1, sceneView.height)) * 1.1
    readonly property real cameraDistance: fitDistance * zoomScale
    readonly property vector3d cameraTarget: terrain.terrainCenter.plus(panOffset)
    readonly property real sceneDepth: cameraDistance
        + Math.cos(cameraPitch * Math.PI / 180)
          * (panOffset.x * Math.sin(cameraYaw * Math.PI / 180)
             + panOffset.z * Math.cos(cameraYaw * Math.PI / 180))
    // Preserve perspective depth precision when zoomed inside the full map bounds.
    readonly property real nearPlane: Math.max(cameraDistance * 0.05, sceneDepth - frameRadius * 1.2)
    readonly property real farPlane: Math.max(nearPlane + 1, sceneDepth + frameRadius * 1.2)
    readonly property real halfHeight: frameRadius * 1.1 * zoomScale
                                      / Math.min(1, Math.max(1, sceneView.width) / Math.max(1, sceneView.height))
    readonly property var projectionState: [
        sceneView.camera.sceneTransform, nearPlane, farPlane, halfHeight,
        perspective, sceneView.width, sceneView.height, terrain.generationCount
    ]

    NumberAnimation {
        objectName: "waterAnimation"
        target: root
        property: "waterTime"
        from: 0
        to: 120
        duration: 120000
        loops: Animation.Infinite
        running: true
    }

    function resetCamera() {
        cameraYaw = 35
        cameraPitch = 40
        zoomScale = 1
        panOffset = Qt.vector3d(0, 0, 0)
        pickedLocation = null
    }

    function navigationInputValid(x, y) {
        if (isFinite(x) && isFinite(y))
            return true
        console.warn("Invalid 3D navigation coordinates")
        controller.setStatusMessage(qsTr("Invalid 3D navigation coordinates"))
        return false
    }

    function orbitBy(dx, dy) {
        if (!navigationInputValid(dx, dy))
            return
        const yaw = cameraYaw + dx * 0.35
        const pitch = cameraPitch + dy * 0.25
        if (!navigationInputValid(yaw, pitch))
            return
        cameraYaw = ((yaw % 360) + 360) % 360
        cameraPitch = ((pitch % 360) + 360) % 360
    }

    function zoomBy(steps) {
        if (!navigationInputValid(steps, 0))
            return
        const scale = zoomScale * Math.pow(0.85, steps)
        if (!isFinite(scale) || scale <= 0) {
            console.warn("3D zoom exceeds numeric range")
            controller.setStatusMessage(qsTr("3D zoom exceeds numeric range"))
            return
        }
        zoomScale = scale
    }

    function planePoint(x, y) {
        x = Math.max(0, Math.min(sceneView.width, x))
        y = Math.max(0, Math.min(sceneView.height, y))
        const near = sceneView.mapTo3DScene(Qt.vector3d(x, y, 0))
        const end = sceneView.mapTo3DScene(Qt.vector3d(x, y, frameRadius))
        const direction = end.minus(near).normalized()
        // The navigation plane may lie before clipNear after panning; use the camera plane, not the pick ray origin.
        const origin = perspective ? sceneView.camera.scenePosition : near.minus(direction.times(nearPlane))
        if (Math.abs(direction.y) < 0.000001) {
            console.warn("Unable to intersect the 3D camera's pan plane")
            controller.setStatusMessage(qsTr("Unable to pan the 3D camera"))
            return null
        }
        return origin.plus(direction.times((cameraTarget.y - origin.y) / direction.y))
    }

    function panBetween(x0, y0, x1, y1) {
        if (!navigationInputValid(x0, y0) || !navigationInputValid(x1, y1))
            return
        const before = planePoint(x0, y0)
        const after = planePoint(x1, y1)
        if (before === null || after === null)
            return
        const offset = panOffset.plus(before.minus(after))
        const length = Math.hypot(offset.x, offset.z)
        const scale = length > frameRadius * 2 ? frameRadius * 2 / length : 1
        panOffset = Qt.vector3d(offset.x * scale, 0, offset.z * scale)
    }

    function panBy(dx, dy) {
        panBetween(sceneView.width / 2, sceneView.height / 2,
                   sceneView.width / 2 + dx, sceneView.height / 2 + dy)
    }

    function projectPoint(point) {
        // mapFrom3DScene itself does not expose camera changes to QML bindings.
        projectionState
        return sceneView.mapFrom3DScene(point)
    }

    function pickAt(x, y) {
        if (!navigationInputValid(x, y))
            return { hit: false }
        if (x < 0 || y < 0 || x >= sceneView.width || y >= sceneView.height) {
            pickedLocation = null
            controller.setStatusMessage(qsTr("No terrain surface under pointer"))
            return { hit: false }
        }
        if (terrain.generationCount === 0) {
            controller.setStatusMessage(qsTr("Terrain is still loading"))
            return { hit: false }
        }
        const origin = sceneView.mapTo3DScene(Qt.vector3d(x, y, 0))
        const end = sceneView.mapTo3DScene(Qt.vector3d(x, y, farPlane - nearPlane))
        const direction = end.minus(origin)
        const result = terrain.pickRay(origin, direction, direction.length())
        pickedLocation = result.hit ? result : null
        if (result.error) {
            controller.setStatusMessage(qsTr("Unable to pick terrain: %1").arg(result.error))
        } else if (result.hit) {
            controller.setStatusMessage(qsTr("Longitude %1, latitude %2, synthetic elevation %3 m")
                .arg(result.longitude.toFixed(6)).arg(result.latitude.toFixed(6))
                .arg(result.elevationMetres.toFixed(1)))
        } else {
            controller.setStatusMessage(qsTr("No terrain surface under pointer"))
        }
        return result
    }

    View3D {
        id: sceneView
        objectName: "terrainPreviewView"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: cameraControls.visible ? cameraControls.top : parent.bottom
        anchors.bottomMargin: cameraControls.visible ? 4 : 0
        renderMode: View3D.Offscreen
        camera: root.perspective ? perspectiveCamera : orthographicCamera
        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: "#071327"
            debugSettings: DebugSettings { wireframeEnabled: root.wireframe }
        }

        Node {
            position: root.cameraTarget
            eulerRotation: Qt.vector3d(-root.cameraPitch, root.cameraYaw, 0)
            OrthographicCamera {
                id: orthographicCamera
                objectName: "terrainOrthographicCamera"
                z: root.cameraDistance
                clipNear: root.nearPlane
                clipFar: root.farPlane
                horizontalMagnification: Math.max(1, sceneView.height)
                                         / (root.halfHeight * 2)
                verticalMagnification: horizontalMagnification
            }
            PerspectiveCamera {
                id: perspectiveCamera
                objectName: "terrainPerspectiveCamera"
                z: root.cameraDistance
                clipNear: root.nearPlane
                clipFar: root.farPlane
                fieldOfView: 45
            }
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-20, -30, 0)
            brightness: 2
            castsShadow: false
        }
        Node {
            AircraftGeometry {
                id: sharedAircraftMesh
                objectName: "sharedAircraftGeometry"
            }
        }

        Model {
            visible: terrain.generationCount > 0
            geometry: TerrainGeometry {
                id: terrain
                objectName: "terrainGeometry"
                contours: controller.terrainContours()
                inlandWaterEnabled: (mapViewModel.displayMask & 256) !== 0
                onMeshChanged: root.pickedLocation = null
                onErrorChanged: {
                    if (errorString.length > 0)
                        root.terrainError(errorString)
                }
            }
            Repeater3D {
                model: [
                    { name: "main", type: 0, mask: 4096, palette: 12 },
                    { name: "minor", type: 1, mask: 16384, palette: 14 },
                    { name: "motorway", type: 2, mask: 65536, palette: 16 },
                    { name: "railway", type: 3, mask: 1048576, palette: 20 }
                ]
                delegate: Model {
                    required property var modelData
                    objectName: "terrainRoadModel_" + modelData.name
                    visible: road.enabled && !road.busy && road.generationCount > 0
                    geometry: TerrainRoadGeometry {
                        id: road
                        objectName: "terrainRoadGeometry_" + modelData.name
                        terrain: root.terrainGeometry
                        sources: controller.terrainRoadSources
                        roadType: modelData.type
                        enabled: (mapViewModel.displayMask & modelData.mask) !== 0
                        onErrorChanged: {
                            if (errorString.length > 0)
                                root.terrainError(errorString)
                        }
                    }
                    materials: PrincipledMaterial {
                        objectName: "terrainRoadMaterial_" + modelData.name
                        baseColor: controller.terrainLayerColor(modelData.palette)
                        lighting: PrincipledMaterial.NoLighting
                        alphaMode: PrincipledMaterial.Blend
                    }
                }
            }
            materials: PrincipledMaterial {
                baseColor: "#008000"
                roughness: 1
                cullMode: Material.NoCulling
            }
        }
        Repeater3D {
            model: flightTracking && (mapViewModel.displayMask & 67108864) !== 0 ? flightTracking.aircraft : []
            delegate: AircraftModel {
                terrain: root.terrainGeometry
                aircraftMesh: sharedAircraftMesh
                markerSize: Math.max(150, root.frameRadius * Math.sqrt(root.zoomScale) * 0.22) / 12
            }
        }
        Repeater3D {
            model: root.busTracksEnabled ? root.trackedBuses : []
            delegate: BusModel {
                terrain: root.terrainGeometry
                markerSize: 2 * Math.max(12, root.frameRadius * Math.sqrt(root.zoomScale) * 0.004)
                bodyColor: controller.terrainLayerColor(38)
            }
        }
        Model {
            objectName: "terrainFlightTrailsModel"
            visible: trails.enabled
            geometry: TerrainFlightTrailGeometry {
                id: trails
                objectName: "terrainFlightTrails"
                terrain: root.terrainGeometry
                aircraft: flightTracking ? flightTracking.aircraft : []
                enabled: (mapViewModel.displayMask & 268435456) !== 0
                width: Math.max(30, root.frameRadius * root.zoomScale * 0.014)
                onErrorChanged: {
                    if (errorString.length > 0)
                        root.terrainError(errorString)
                }
            }
            materials: PrincipledMaterial {
                baseColor: controller.terrainLayerColor(28)
                lighting: PrincipledMaterial.NoLighting
                vertexColorsEnabled: true
                alphaMode: PrincipledMaterial.Blend
                cullMode: Material.NoCulling
            }
        }
        Model {
            objectName: "terrainSeaModel"
            visible: terrain.generationCount > 0 && terrain.hasSea
            geometry: terrain.seaGeometry
            materials: CustomMaterial {
                objectName: "navySeaCustomMaterial"
                fragmentShader: "qrc:/hmiios2014/shaders/terrainWater.frag"
                sourceBlend: CustomMaterial.SrcAlpha
                destinationBlend: CustomMaterial.OneMinusSrcAlpha
                property real uTime: root.waterTime
                property real uOpacity: root.seaOpacity
            }
        }
        Model {
            objectName: "terrainInlandWaterModel"
            visible: terrain.generationCount > 0 && terrain.hasInlandWater
            geometry: terrain.inlandWaterGeometry
            materials: CustomMaterial {
                objectName: "navyInlandWaterCustomMaterial"
                fragmentShader: "qrc:/hmiios2014/shaders/terrainWater.frag"
                sourceBlend: CustomMaterial.SrcAlpha
                destinationBlend: CustomMaterial.OneMinusSrcAlpha
                property real uTime: root.waterTime
                property real uOpacity: root.inlandWaterOpacity
            }
        }
    }

    MouseArea {
        id: navigation
        objectName: "terrainNavigation"
        anchors.fill: sceneView
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        preventStealing: true
        property real previousX
        property real previousY
        property real pressX
        property real pressY
        property bool dragged: false
        onPressed: function(mouse) {
            forceActiveFocus()
            previousX = pressX = mouse.x
            previousY = pressY = mouse.y
            dragged = false
        }
        onPositionChanged: function(mouse) {
            if (!pressed)
                return
            dragged = dragged || Math.hypot(mouse.x - pressX, mouse.y - pressY) > 6
            if (dragged) {
                if ((pressedButtons & (Qt.RightButton | Qt.MiddleButton)) !== 0
                    || (mouse.modifiers & Qt.ShiftModifier) === 0)
                    root.panBetween(previousX, previousY, mouse.x, mouse.y)
                else
                    root.orbitBy(mouse.x - previousX, mouse.y - previousY)
            }
            previousX = mouse.x
            previousY = mouse.y
        }
        onClicked: function(mouse) {
            if (!dragged && mouse.button === Qt.LeftButton)
                root.pickAt(mouse.x, mouse.y)
        }
        onDoubleClicked: root.resetCamera()
        onWheel: function(wheel) {
            forceActiveFocus()
            root.zoomBy(wheel.angleDelta.y !== 0 ? wheel.angleDelta.y / 120 : wheel.pixelDelta.y / 40)
            wheel.accepted = true
        }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_R) {
                root.resetCamera()
            } else if (event.key === Qt.Key_P) {
                root.perspective = !root.perspective
            } else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) {
                root.zoomBy(1)
            } else if (event.key === Qt.Key_Minus) {
                root.zoomBy(-1)
            } else if (event.key >= Qt.Key_Left && event.key <= Qt.Key_Down) {
                const dx = event.key === Qt.Key_Left ? -30 : event.key === Qt.Key_Right ? 30 : 0
                const dy = event.key === Qt.Key_Up ? -30 : event.key === Qt.Key_Down ? 30 : 0
                if ((event.modifiers & Qt.ShiftModifier) !== 0)
                    root.panBy(dx, dy)
                else
                    root.orbitBy(dx, dy)
            } else {
                return
            }
            event.accepted = true
        }
    }

    Item {
        anchors.fill: sceneView
        clip: true
        Repeater {
            model: flightTracking && (mapViewModel.displayMask & 134217728) !== 0 ? flightTracking.aircraft : []
            delegate: TerrainMarkerLabel {
                required property var modelData
                objectName: "terrainFlightLabel_" + modelData.hex
                viewport: root
                readonly property var location: terrain.generationCount > 0
                    ? terrain.flightPosition(modelData.latitude, modelData.longitude, modelData.altitude)
                    : { visible: false }
                worldPosition: location.position || Qt.vector3d(0, 0, 0)
                markerVisible: location.visible
                text: controller.terrainFlightLabel(modelData.callsign || "", modelData.altitude)
            }
        }
        Repeater {
            model: root.busLabelsEnabled ? root.trackedBuses : []
            delegate: TerrainMarkerLabel {
                required property var modelData
                objectName: "terrainBusLabel_" + modelData.id
                viewport: root
                readonly property var location: terrain.generationCount > 0
                    ? terrain.groundPosition(modelData.latitude, modelData.longitude)
                    : { visible: false }
                worldPosition: location.position ? location.position.plus(Qt.vector3d(0, 2, 0)) : Qt.vector3d(0, 0, 0)
                markerVisible: location.visible
                verticalOffset: -30
                text: modelData.label
            }
        }
    }

    Label {
        visible: sceneView.height > 120
        anchors.top: sceneView.top
        anchors.left: sceneView.left
        anchors.right: compass.visible ? compass.left : sceneView.right
        anchors.topMargin: 12
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: "#e6edf3"
        text: terrain.busy ? qsTr("Preparing shoreline terrain...")
                           : qsTr("Synthetic terrain - %1x height\nDrag: pan; Shift drag: orbit; right/middle drag: pan; wheel: zoom; click: coordinates")
                             .arg(terrain.verticalExaggeration)
    }

    TerrainCompass {
        id: compass
        anchors.top: sceneView.top
        anchors.right: sceneView.right
        yaw: root.cameraYaw
        pitch: root.cameraPitch
        visible: sceneView.width >= width && sceneView.height >= height
    }

    Row {
        id: cameraControls
        objectName: "terrainControls"
        visible: root.height >= 80
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: 12
        spacing: 8
        CheckBox {
            text: qsTr("Wireframe")
            palette.windowText: "#e6edf3"
            palette.text: "#e6edf3"
            checked: root.wireframe
            onToggled: root.wireframe = checked
        }
        CheckBox {
            objectName: "terrainPerspectiveToggle"
            text: qsTr("Perspective")
            palette.windowText: "#e6edf3"
            palette.text: "#e6edf3"
            checked: root.perspective
            onToggled: root.perspective = checked
        }
        Button {
            objectName: "terrainResetButton"
            text: qsTr("Reset")
            onClicked: root.resetCamera()
        }
    }
}
