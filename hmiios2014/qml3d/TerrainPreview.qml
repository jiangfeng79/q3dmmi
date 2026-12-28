import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick3D
import QtQuick3D.Effects
import HMIIOS.Terrain 1.0
import "../qml"
import "../qml/components"

Item {
    id: root
    objectName: "terrainPreview"
    property real cameraYaw: 35
    property real cameraPitch: 40
    property real cameraRoll: 0
    property real zoomScale: 1
    property vector3d panOffset: Qt.vector3d(0, 0, 0)
    property bool perspective: true
    property bool wireframe: false
    property real seaOpacity: 0.92
    property real inlandWaterOpacity: 0.78
    property var pickedLocation: null
    property bool cameraConfigReady: false
    Theme {
        id: terrainTheme
        currentTheme: String(appConfig.values["app.theme"] || "dark")
    }
    Fxaa {
        id: terrainFxaa
        objectName: "terrainFxaa"
    }
    Component.onCompleted: {
        cameraYaw = Number(appConfig.values["terrainCamera.yaw"])
        cameraPitch = Number(appConfig.values["terrainCamera.pitch"])
        cameraRoll = Number(appConfig.values["terrainCamera.roll"])
        zoomScale = Number(appConfig.values["terrainCamera.zoomScale"])
        panOffset = Qt.vector3d(Number(appConfig.values["terrainCamera.panX"]),
                               Number(appConfig.values["terrainCamera.panY"]),
                               Number(appConfig.values["terrainCamera.panZ"]))
        cameraConfigReady = true
    }
    onCameraYawChanged: saveCameraSetting("yaw", cameraYaw)
    onCameraPitchChanged: saveCameraSetting("pitch", cameraPitch)
    onCameraRollChanged: saveCameraSetting("roll", cameraRoll)
    onZoomScaleChanged: saveCameraSetting("zoomScale", zoomScale)
    onPanOffsetChanged: {
        saveCameraSetting("panX", panOffset.x)
        saveCameraSetting("panY", panOffset.y)
        saveCameraSetting("panZ", panOffset.z)
    }

    function saveCameraSetting(name, value) {
        if (!cameraConfigReady)
            return
        if (!isFinite(value) || (name === "zoomScale" && value <= 0)
                || !appConfig.setValue("terrainCamera", name, String(value))) {
            console.warn("Unable to save 3D camera setting:", name, value)
            controller.setStatusMessage(qsTr("Unable to save the 3D camera position"))
        }
    }
    function configuredLandUseHiddenTypes() {
        const value = appConfig.values["display.landUsageHiddenTypes"]
        try {
            const types = JSON.parse(value)
            if (!Array.isArray(types) || types.some(type => typeof type !== "string" || type.trim().length === 0))
                throw new Error("expected an array of nonempty type names")
            return types
        } catch (error) {
            console.warn("Invalid saved land-use filter:", error)
            controller.setStatusMessage(qsTr("Invalid saved land-use filter; all types are shown"))
            return []
        }
    }

    function saveLandUseTypeVisibility(type, visible) {
        const hidden = []
        for (const existing of landUseGeometry.hiddenTypes) {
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
    readonly property bool buildingsEnabled: (mapViewModel.displayMask & 1024) !== 0
    readonly property bool landUsageEnabled: Math.floor(mapViewModel.displayMask / 64) % 2 !== 0
    // JavaScript bitwise operators truncate the 64-bit display mask.
    readonly property bool busTracksEnabled: Math.floor(mapViewModel.displayMask / 274877906944) % 2 !== 0
    readonly property bool busLabelsEnabled: Math.floor(mapViewModel.displayMask / 549755813888) % 2 !== 0
    readonly property var railwayStations: controller.terrainRailwayStations()
    readonly property var routeStops: {
        const stops = []
        const routes = busInfo ? busInfo.routes : []
        for (const route of routes) {
            if (route.direction !== 1 && route.direction !== 2)
                continue
            for (const stop of route.stops) {
                const latitude = Number(stop.latitude)
                const longitude = Number(stop.longitude)
                if (!isFinite(latitude) || !isFinite(longitude) || (latitude === 0 && longitude === 0))
                    continue
                stops.push({
                    id: route.serviceNo + "_" + route.direction + "_" + stop.busStopCode + "_" + stop.sequence,
                    direction: route.direction,
                    latitude: latitude,
                    longitude: longitude,
                    label: "D" + route.direction + ": " + (stop.description || stop.busStopCode)
                           + " (" + stop.busStopCode + ")"
                })
            }
        }
        return stops
    }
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
    readonly property int renderFps: hud.refreshRate
    readonly property real frameRadius: Math.max(1, terrain.terrainRadius)
    readonly property real fitDistance: frameRadius / Math.sin(22.5 * Math.PI / 180)
                                       / Math.min(1, Math.max(1, sceneView.width) / Math.max(1, sceneView.height)) * 1.1
    readonly property real cameraDistance: fitDistance * zoomScale
    readonly property vector3d cameraTarget: terrain.terrainCenter.plus(panOffset)
    readonly property real sceneDepth: cameraDistance
        + Math.cos(cameraPitch * Math.PI / 180)
          * (panOffset.x * Math.sin(cameraYaw * Math.PI / 180)
             + panOffset.z * Math.cos(cameraYaw * Math.PI / 180))
    // Qt's viewport mapping rejects the small homogeneous coordinates produced by very distant near planes.
    readonly property real nearPlane: perspective
        ? Math.min(25000, Math.max(cameraDistance * 0.05, sceneDepth - frameRadius * 1.2))
        : Math.max(cameraDistance * 0.05, sceneDepth - frameRadius * 1.2)
    readonly property real farPlane: Math.max(nearPlane + 1, sceneDepth + frameRadius * 1.2)
    readonly property real halfHeight: frameRadius * 1.1 * zoomScale
                                      / Math.min(1, Math.max(1, sceneView.width) / Math.max(1, sceneView.height))
    readonly property real mapScale: sceneView.height / (2 * (perspective
        ? cameraDistance * Math.tan(22.5 * Math.PI / 180) : halfHeight))
    readonly property var projectionState: [
        sceneView.camera.sceneTransform, nearPlane, farPlane, halfHeight,
        perspective, sceneView.width, sceneView.height, terrain.generationCount
    ]
    readonly property rect buildingLabelViewBounds: {
        if ((mapViewModel.displayMask & 2048) === 0 || mapScale <= 0.6 || terrain.generationCount === 0
                || sceneView.width <= 0 || sceneView.height <= 0)
            return Qt.rect(0, 0, 0, 0)
        projectionState
        const w = sceneView.width
        const h = sceneView.height
        const depth = farPlane - nearPlane
        return terrain.buildingLabelBounds([
            sceneView.mapTo3DScene(Qt.vector3d(0, 0, 0)),
            sceneView.mapTo3DScene(Qt.vector3d(w, 0, 0)),
            sceneView.mapTo3DScene(Qt.vector3d(w, h, 0)),
            sceneView.mapTo3DScene(Qt.vector3d(0, h, 0)),
            sceneView.mapTo3DScene(Qt.vector3d(0, 0, depth)),
            sceneView.mapTo3DScene(Qt.vector3d(w, 0, depth)),
            sceneView.mapTo3DScene(Qt.vector3d(w, h, depth)),
            sceneView.mapTo3DScene(Qt.vector3d(0, h, depth))
        ])
    }
    property rect buildingLabelBounds: Qt.rect(0, 0, 0, 0)
    onBuildingLabelViewBoundsChanged: {
        const view = buildingLabelViewBounds
        if (view.width <= 0 || view.height <= 0) {
            buildingLabelBounds = Qt.rect(0, 0, 0, 0)
            return
        }
        const retained = buildingLabelBounds
        const marginX = 0.002
        const marginY = 0.002
        if (view.x >= retained.x && view.y >= retained.y
                && view.x + view.width <= retained.x + retained.width
                && view.y + view.height <= retained.y + retained.height
                && view.width + marginX * 2 >= retained.width * 0.8
                && view.height + marginY * 2 >= retained.height * 0.8)
            return
        buildingLabelBounds = Qt.rect(view.x - marginX, view.y - marginY,
                                      view.width + marginX * 2, view.height + marginY * 2)
    }
    property var buildingLabelPositionCache: ({ generation: -1, revision: -1, positions: new Map() })
    readonly property var buildingLabelCandidates: {
        const revision = controller.terrainBuildingLabelsRevision
        const generation = terrain.generationCount
        if (buildingLabelBounds.width <= 0 || buildingLabelBounds.height <= 0)
            return []
        const cache = buildingLabelPositionCache
        if (cache.generation !== generation || cache.revision !== revision) {
            cache.positions.clear()
            cache.generation = generation
            cache.revision = revision
        }
        const candidates = []
        for (const label of controller.terrainBuildingLabels(buildingLabelBounds)) {
            let location = cache.positions.get(label.id)
            if (location === undefined) {
                location = terrain.groundPosition(label.latitude, label.longitude)
                cache.positions.set(label.id, location)
            }
            if (location.visible)
                candidates.push({ labelId: label.id, labelText: label.text, labelPosition: location.position })
        }
        return candidates
    }

    function resetCamera() {
        cameraYaw = 35
        cameraPitch = 40
        cameraRoll = 0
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

    function hudCoordinates(x, y) {
        projectionState
        if (terrain.generationCount === 0 || !isFinite(x) || !isFinite(y)
                || x < 0 || y < 0 || x >= sceneView.width || y >= sceneView.height)
            return { visible: false }
        const origin = sceneView.mapTo3DScene(Qt.vector3d(x, y, 0))
        const end = sceneView.mapTo3DScene(Qt.vector3d(x, y, farPlane - nearPlane))
        const direction = end.minus(origin)
        if (!isFinite(direction.y) || Math.abs(direction.y) < 0.000001)
            return { visible: false }
        const t = -origin.y / direction.y
        if (!isFinite(t) || t < 0 || t > 1)
            return { visible: false }
        const point = origin.plus(direction.times(t))
        return terrain.mapCoordinates(point.x, point.z)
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
        const result = terrain.pickRay(origin, direction, direction.length(), root.buildingsEnabled)
        pickedLocation = result.hit ? result : null
        if (result.error) {
            controller.setStatusMessage(qsTr("Unable to pick terrain: %1").arg(result.error))
        } else if (result.hit) {
            controller.setStatusMessage(qsTr("Longitude %1, latitude %2, elevation %3 m")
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
        anchors.bottom: parent.bottom
        renderMode: View3D.Offscreen
        camera: root.perspective ? perspectiveCamera : orthographicCamera
        environment: SceneEnvironment {
            objectName: "terrainSceneEnvironment"
            backgroundMode: SceneEnvironment.Color
            clearColor: "#071327"
            aoEnabled: appConfig.values["display.terrainAmbientOcclusion"] === "true"
            aoStrength: 50
            aoDistance: 25
            aoSoftness: 50
            aoBias: 0.5
            aoSampleRate: 3
            aoDither: true
            antialiasingMode: Number(appConfig.values["display.terrainAntialiasing"]) < 2
                              ? SceneEnvironment.NoAA : SceneEnvironment.MSAA
            effects: Number(appConfig.values["display.terrainAntialiasing"]) === 1 ? [terrainFxaa] : []
            antialiasingQuality: {
                switch (Number(appConfig.values["display.terrainAntialiasing"])) {
                case 2: return SceneEnvironment.Medium
                case 8: return SceneEnvironment.VeryHigh
                default: return SceneEnvironment.High
                }
            }
            debugSettings: DebugSettings { wireframeEnabled: root.wireframe }
        }

        Node {
            objectName: "terrainCameraRig"
            position: root.cameraTarget
            eulerRotation: Qt.vector3d(-root.cameraPitch, root.cameraYaw, root.cameraRoll)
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
            objectName: "terrainSunLight"
            eulerRotation: Qt.vector3d(-20, -30, 0)
            ambientColor: "#808080"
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
                onMeshChanged: {
                    root.pickedLocation = null
                }
                onErrorChanged: {
                    if (errorString.length > 0)
                        root.terrainError(errorString)
                }
                onHdbError: function(message) {
                    controller.setStatusMessage(qsTr("Unable to load HDB buildings: %1").arg(message))
                }
            }
            Repeater3D {
                model: [
                    { name: "main", type: 0, mask: 4096, palette: 12 },
                    { name: "minor", type: 1, mask: 16384, palette: 14 },
                    { name: "motorway", type: 2, mask: 65536, palette: 16 },
                    { name: "aeroway", type: 6, mask: 262144, palette: 18 },
                    { name: "railway", type: 3, mask: 1048576, palette: 20 },
                    { name: "busRoute1", type: 4, mask: 1073741824, palette: 30 },
                    { name: "busRoute2", type: 5, mask: 4294967296, palette: 32 }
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
                        enabled: Math.floor(mapViewModel.displayMask / modelData.mask) % 2 !== 0
                        onErrorChanged: {
                            if (errorString.length > 0)
                                root.terrainError(errorString)
                        }
                    }
                    materials: PrincipledMaterial {
                        objectName: "terrainRoadMaterial_" + modelData.name
                        readonly property bool busRoute: modelData.type === 4 || modelData.type === 5
                        baseColor: controller.terrainLayerColor(modelData.palette)
                        lighting: busRoute ? PrincipledMaterial.FragmentLighting : PrincipledMaterial.NoLighting
                        roughness: busRoute ? 0.2 : 0
                        specularAmount: busRoute ? 0.9 : 0.5
                        clearcoatAmount: busRoute ? 0.6 : 0
                        alphaMode: PrincipledMaterial.Blend
                    }
                }
            }
            materials: PrincipledMaterial {
                id: landMaterial
                objectName: "terrainLandMaterial"
                baseColor: Qt.rgba(0, 0.5, 0, 0.65)
                alphaMode: PrincipledMaterial.Blend
                roughness: 0.18
                specularAmount: 0.8
                clearcoatAmount: 0.8
                cullMode: Material.NoCulling
            }
        }
        Model {
            id: landUseModel
            objectName: "terrainLandUseModel"
            visible: root.landUsageEnabled && !landUseGeometry.busy && terrain.generationCount > 0
                     && landUseGeometry.visibleVertexCount > 0
            geometry: TerrainLandUseGeometry {
                id: landUseGeometry
                objectName: "terrainLandUseGeometry"
                terrain: root.terrainGeometry
                enabled: root.landUsageEnabled
                hiddenTypes: root.configuredLandUseHiddenTypes()
                onErrorChanged: {
                    if (errorString.length > 0)
                        root.terrainError(errorString)
                }
            }
            materials: PrincipledMaterial {
                objectName: "terrainLandUseMaterial"
                baseColor: Qt.rgba(1, 1, 1, 0.82)
                vertexColorsEnabled: true
                emissiveFactor: Qt.vector3d(2.4, 2.4, 2.4)
                lighting: PrincipledMaterial.NoLighting
                alphaMode: PrincipledMaterial.Blend
                cullMode: Material.NoCulling
                roughness: 1
            }
        }
        Repeater3D {
            model: terrain.landPatches
            delegate: Model {
                required property var meshGeometry
                objectName: "terrainLandPatchModel"
                visible: terrain.generationCount === 0
                geometry: meshGeometry
                materials: landMaterial
            }
        }
        Model {
            objectName: "terrainLandEdgesModel"
            visible: terrain.generationCount > 0
            geometry: terrain.landEdgeGeometry
            materials: PrincipledMaterial {
                baseColor: "#008000"
                roughness: 0.18
                specularAmount: 0.8
                clearcoatAmount: 0.8
                cullMode: Material.NoCulling
            }
        }
        Repeater3D {
            model: terrain.hdbBuildings
            delegate: Model {
                required property var meshGeometry
                objectName: "terrainHdbBuildingsModel"
                visible: terrain.generationCount > 0 && root.buildingsEnabled
                geometry: meshGeometry
                materials: CustomMaterial {
                    objectName: "terrainHdbBuildingMaterial"
                    fragmentShader: "qrc:/hmiios2014/shaders/hdbBuilding.frag"
                    property color wallColor: "#D6B38F"
                    property color roofColor: "#EAD5B6"
                    property color edgeColor: "#806249"
                    cullMode: Material.NoCulling
                }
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
            model: Math.floor(mapViewModel.displayMask / 17179869184) % 2 !== 0
                   || Math.floor(mapViewModel.displayMask / 68719476736) % 2 !== 0 ? root.routeStops : []
            delegate: Model {
                required property var modelData
                objectName: "terrainBusStop_" + modelData.id
                readonly property var location: terrain.generationCount > 0
                    ? terrain.groundPosition(modelData.latitude, modelData.longitude) : { visible: false }
                readonly property real markerSize: Math.max(12, root.frameRadius * Math.sqrt(root.zoomScale) * 0.004)
                visible: location.visible && Math.floor(mapViewModel.displayMask
                         / (modelData.direction === 1 ? 17179869184 : 68719476736)) % 2 !== 0
                source: "#Sphere"
                position: location.position ? location.position.plus(Qt.vector3d(0, 4 + markerSize / 2, 0))
                                            : Qt.vector3d(0, 0, 0)
                scale: Qt.vector3d(markerSize / 100, markerSize / 100, markerSize / 100)
                materials: PrincipledMaterial {
                    baseColor: controller.terrainLayerColor(modelData.direction === 1 ? 34 : 36)
                    lighting: PrincipledMaterial.NoLighting
                    alphaMode: PrincipledMaterial.Blend
                }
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
                baseColor: "white"
                lighting: PrincipledMaterial.NoLighting
                vertexColorsEnabled: true
                alphaMode: PrincipledMaterial.Blend
                cullMode: Material.NoCulling
            }
        }
        Model {
            objectName: "terrainWaterUnderLandModel"
            visible: terrain.generationCount > 0
            y: -terrain.landBoardHeight
            geometry: terrain
            // Opaque backing supplies depth for ambient occlusion beneath the translucent board.
            materials: PrincipledMaterial {
                objectName: "terrainWaterUnderLandMaterial"
                baseColor: "#092647"
                roughness: 0.65
            }
        }
        Model {
            objectName: "terrainSeaModel"
            visible: !root.wireframe && terrain.generationCount > 0 && terrain.hasSea
            geometry: terrain.seaGeometry
            materials: CustomMaterial {
                id: seaMaterial
                objectName: "terrainSeaMaterial"
                property real waterOpacity: root.seaOpacity
                property real waveStrength: 80.0
                property real waveHeightLimit: terrain.seaWaveHeightLimit
                property real waveShadingStrength: 8.0
                property real waveTileSize: 4096.0
                property TextureInput oceanMap: TextureInput {
                    texture: Texture {
                        id: oceanTexture
                        tilingModeHorizontal: Texture.Repeat
                        tilingModeVertical: Texture.Repeat
                        textureData: OceanFftTexture {
                            id: oceanAnimation
                            objectName: "waterAnimation"
                            wavesEnabled: appConfig.values["display.terrainWaves"] === "true"
                            onErrorChanged: {
                                if (errorString.length > 0) {
                                    console.warn("Ocean waves unavailable:", errorString)
                                    controller.setStatusMessage(qsTr("Ocean waves unavailable; showing static water: %1").arg(errorString))
                                }
                            }
                        }
                    }
                }
                property TextureInput oceanDisplacementMap: TextureInput {
                    texture: Texture {
                        id: oceanDisplacementTexture
                        tilingModeHorizontal: Texture.Repeat
                        tilingModeVertical: Texture.Repeat
                        textureData: oceanAnimation.displacementTexture
                    }
                }
                shadingMode: CustomMaterial.Shaded
                sourceBlend: CustomMaterial.SrcAlpha
                destinationBlend: CustomMaterial.OneMinusSrcAlpha
                vertexShader: "qrc:/ocean_fft/ocean.vert"
                fragmentShader: "qrc:/ocean_fft/oceanSea.frag"
            }
        }
        Model {
            objectName: "terrainInlandWaterModel"
            visible: !root.wireframe && terrain.generationCount > 0 && terrain.hasInlandWater
            geometry: terrain.inlandWaterGeometry
            materials: CustomMaterial {
                id: inlandWaterMaterial
                objectName: "terrainInlandWaterMaterial"
                property real waterOpacity: root.inlandWaterOpacity
                property real waveStrength: 0.3
                property real waveHeightLimit: 1.0
                property real waveShadingStrength: 0.3
                property real waveTileSize: 1024.0
                property TextureInput oceanDisplacementMap: TextureInput { texture: oceanDisplacementTexture }
                property TextureInput oceanMap: TextureInput { texture: oceanTexture }
                shadingMode: CustomMaterial.Unshaded
                sourceBlend: CustomMaterial.SrcAlpha
                destinationBlend: CustomMaterial.OneMinusSrcAlpha
                vertexShader: "qrc:/ocean_fft/ocean.vert"
                fragmentShader: "qrc:/ocean_fft/ocean.frag"
            }
        }
        Model {
            objectName: "terrainSeaWireModel"
            visible: root.wireframe && terrain.generationCount > 0 && terrain.hasSea
            geometry: terrain.seaWireGeometry
            materials: CustomMaterial {
                property real waveStrength: seaMaterial.waveStrength
                property real waveHeightLimit: seaMaterial.waveHeightLimit
                property real waveTileSize: seaMaterial.waveTileSize
                property TextureInput oceanDisplacementMap: TextureInput { texture: oceanDisplacementTexture }
                property TextureInput oceanMap: TextureInput { texture: oceanTexture }
                shadingMode: CustomMaterial.Unshaded
                vertexShader: "qrc:/ocean_fft/ocean.vert"
                fragmentShader: "qrc:/ocean_fft/oceanWire.frag"
            }
        }
        Model {
            objectName: "terrainInlandWaterWireModel"
            visible: root.wireframe && terrain.generationCount > 0 && terrain.hasInlandWater
            geometry: terrain.inlandWaterWireGeometry
            materials: CustomMaterial {
                property real waveStrength: inlandWaterMaterial.waveStrength
                property real waveHeightLimit: inlandWaterMaterial.waveHeightLimit
                property real waveTileSize: inlandWaterMaterial.waveTileSize
                property TextureInput oceanDisplacementMap: TextureInput { texture: oceanDisplacementTexture }
                property TextureInput oceanMap: TextureInput { texture: oceanTexture }
                shadingMode: CustomMaterial.Unshaded
                vertexShader: "qrc:/ocean_fft/ocean.vert"
                fragmentShader: "qrc:/ocean_fft/oceanWire.frag"
            }
        }
    }

    MouseArea {
        id: navigation
        objectName: "terrainNavigation"
        anchors.fill: sceneView
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        hoverEnabled: true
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
        TerrainBuildingLabelItem {
            objectName: "terrainBuildingLabels"
            anchors.fill: parent
            labels: root.buildingLabelCandidates
            cameraTransform: sceneView.camera.sceneTransform
            perspective: root.perspective
            fieldOfView: perspectiveCamera.fieldOfView
            magnification: orthographicCamera.verticalMagnification
            clipNear: root.nearPlane
            clipFar: root.farPlane
        }
        Repeater {
            model: (mapViewModel.displayMask & 50331648) !== 0 ? root.railwayStations : []
            delegate: Item {
                required property var modelData
                objectName: "terrainRailwayStation_" + modelData.index
                readonly property var location: terrain.generationCount > 0
                    ? terrain.groundPosition(modelData.latitude, modelData.longitude) : { visible: false }
                readonly property vector3d screenPosition: root.projectPoint(
                    location.position || Qt.vector3d(0, 0, 0))
                width: 6
                height: 6
                x: screenPosition.x - width / 2
                y: screenPosition.y - height / 2
                visible: location.visible && isFinite(screenPosition.x) && isFinite(screenPosition.y)
                    && isFinite(screenPosition.z) && screenPosition.z >= 0
                    && screenPosition.z <= root.farPlane - root.nearPlane
                    && screenPosition.x >= 0 && screenPosition.x < sceneView.width
                    && screenPosition.y >= 0 && screenPosition.y < sceneView.height
                Rectangle {
                    objectName: "terrainRailwayStationMarker_" + modelData.index
                    anchors.fill: parent
                    radius: width / 2
                    color: controller.terrainLayerColor(modelData.colorIndex)
                    visible: (mapViewModel.displayMask & 16777216) !== 0
                }
                Text {
                    objectName: "terrainRailwayStationLabel_" + modelData.index
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.top
                    text: modelData.name
                    color: "white"
                    font.pixelSize: 12
                    style: Text.Outline
                    styleColor: "#071327"
                    visible: (mapViewModel.displayMask & 33554432) !== 0 && root.mapScale > 0.5
                }
            }
        }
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
            model: Math.floor(mapViewModel.displayMask / 34359738368) % 2 !== 0
                   || Math.floor(mapViewModel.displayMask / 137438953472) % 2 !== 0 ? root.routeStops : []
            delegate: TerrainMarkerLabel {
                required property var modelData
                objectName: "terrainBusStopLabel_" + modelData.id
                viewport: root
                readonly property var location: terrain.generationCount > 0
                    ? terrain.groundPosition(modelData.latitude, modelData.longitude) : { visible: false }
                worldPosition: location.position ? location.position.plus(Qt.vector3d(0, 4, 0))
                                                 : Qt.vector3d(0, 0, 0)
                markerVisible: location.visible && root.mapScale > 0.5 && Math.floor(mapViewModel.displayMask
                               / (modelData.direction === 1 ? 34359738368 : 137438953472)) % 2 !== 0
                text: modelData.label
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
        text: terrain.busy ? terrain.landPatchCount > 0
                                ? qsTr("Loading shoreline terrain: %1 patches").arg(terrain.landPatchCount)
                                : qsTr("Preparing shoreline terrain...")
              : terrain.hdbLoading ? qsTr("Loading HDB buildings...")
              : qsTr("Drag: pan; Shift drag: orbit; right/middle drag: pan; wheel: zoom; click: coordinates")
    }

    TerrainCompass {
        id: compass
        anchors.top: sceneView.top
        anchors.right: sceneView.right
        yaw: root.cameraYaw
        pitch: root.cameraPitch
        visible: sceneView.width >= width && sceneView.height >= height
    }

    Rectangle {
        id: landUseLegend
        objectName: "terrainLandUseLegend"
        visible: root.landUsageEnabled && !landUseGeometry.busy && landUseGeometry.typeLegend.length > 0
                 && sceneView.width > 330 && sceneView.height > 150
        anchors.top: compass.bottom
        anchors.right: sceneView.right
        anchors.topMargin: 8
        anchors.rightMargin: 12
        width: 176
        height: Math.min(250, Math.max(100, sceneView.height - compass.height - 110))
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
                id: landUseLegendScrollView
                objectName: "terrainLandUseLegendScrollView"
                width: parent.width
                height: parent.height - 25
                clip: true
                contentWidth: availableWidth
                contentHeight: landUseLegendItems.implicitHeight
                rightPadding: landUseLegendScrollBar.visible ? landUseLegendScrollBar.width : 0

                Column {
                    id: landUseLegendItems
                    objectName: "terrainLandUseLegendItems"
                    width: landUseLegendScrollView.availableWidth
                    spacing: 3

                    Repeater {
                        model: landUseGeometry.typeLegend
                        delegate: Basic.CheckBox {
                            required property var modelData
                            objectName: "terrainLandUseType_" + modelData.type
                            width: landUseLegendItems.width
                            height: 20
                            padding: 0
                            text: modelData.type
                            checked: landUseGeometry.hiddenTypes.indexOf(modelData.type) === -1
                            onToggled: {
                                if (!root.saveLandUseTypeVisibility(modelData.type, checked))
                                    checked = Qt.binding(() => landUseGeometry.hiddenTypes.indexOf(modelData.type) === -1)
                            }

                            indicator: Rectangle {
                                width: 14
                                height: 14
                                y: (parent.height - height) / 2
                                radius: 2
                                color: parent.checked ? terrainTheme.highlightColor : "transparent"
                                border.color: "#e6edf3"
                                Text {
                                    anchors.centerIn: parent
                                    text: "\u2713"
                                    visible: parent.parent.checked
                                    color: terrainTheme.highlightedTextColor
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
                    id: landUseLegendScrollBar
                    objectName: "terrainLandUseLegendScrollBar"
                    theme: terrainTheme
                    flickable: landUseLegendScrollView.contentItem
                    scrollStep: 26
                    policy: flickable.contentHeight > flickable.height
                            ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right

                    background: Rectangle {
                        color: terrainTheme.panelColor
                        radius: 3
                    }
                }
            }
        }
    }

    Rectangle {
        id: hud
        objectName: "terrainHud"
        anchors.left: sceneView.left
        anchors.bottom: sceneView.bottom
        width: Math.min(330, sceneView.width)
        height: 88
        visible: sceneView.width >= 180 && sceneView.height >= 140
        color: "#80000000"
        clip: true
        readonly property var coordinates: navigation.containsMouse
            ? root.hudCoordinates(navigation.mouseX, navigation.mouseY) : { visible: false }
        readonly property var scaleCoordinates: terrain.generationCount > 0
            ? terrain.mapCoordinates(root.cameraTarget.x, root.cameraTarget.z) : { visible: false }
        readonly property real scalePixels: {
            root.projectionState
            if (!scaleCoordinates.visible || scaleCoordinates.metresPerUnit <= 0)
                return 0
            const half = 926 / scaleCoordinates.metresPerUnit
            const yaw = root.cameraYaw * Math.PI / 180
            const offset = Qt.vector3d(Math.cos(yaw) * half, 0, -Math.sin(yaw) * half)
            const center = Qt.vector3d(root.cameraTarget.x, 0, root.cameraTarget.z)
            const a = root.projectPoint(center.minus(offset))
            const b = root.projectPoint(center.plus(offset))
            if (!isFinite(a.x) || !isFinite(a.y) || !isFinite(a.z)
                    || !isFinite(b.x) || !isFinite(b.y) || !isFinite(b.z)
                    || a.z < 0 || b.z < 0 || a.z > root.farPlane - root.nearPlane
                    || b.z > root.farPlane - root.nearPlane)
                return 0
            const pixels = Math.hypot(b.x - a.x, b.y - a.y)
            return isFinite(pixels) ? pixels : 0
        }
        property int presentedFrames: 0
        property real sampleStart: Date.now()
        property int refreshRate: -1

        Connections {
            target: root.Window.window
            function onFrameSwapped() { ++hud.presentedFrames }
        }
        Timer {
            interval: 1000
            running: root.visible
            repeat: true
            onTriggered: {
                const now = Date.now()
                const elapsed = now - hud.sampleStart
                hud.refreshRate = elapsed > 0 ? Math.round(hud.presentedFrames * 1000 / elapsed) : -1
                hud.presentedFrames = 0
                hud.sampleStart = now
            }
        }
        Column {
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1
            Text {
                objectName: "terrainHudCoordinates"
                text: hud.coordinates.visible
                    ? qsTr("Coord: [%1,%2]").arg(hud.coordinates.longitude.toFixed(6))
                        .arg(hud.coordinates.latitude.toFixed(6))
                    : qsTr("Coord: --")
                font.family: "Courier New"
                font.pixelSize: 16
                font.bold: true
                color: "#bfffffff"
            }
            Text {
                objectName: "terrainHudScale"
                text: hud.scalePixels > 0 ? qsTr("Local scale: %1 px/m").arg((hud.scalePixels / 1852).toFixed(4))
                                         : qsTr("Local scale: --")
                font.family: "Courier New"
                font.pixelSize: 16
                font.bold: true
                color: "#bfffffff"
            }
            Row {
                spacing: 8
                Text {
                    text: hud.scalePixels <= 0 ? qsTr("1 NM: --")
                        : hud.scalePixels < 2 ? qsTr("1 NM: < 2 px")
                        : hud.scalePixels > hud.width - 80 ? qsTr("1 NM: off scale") : qsTr("1 NM:")
                    font.family: "Courier New"
                    font.pixelSize: 16
                    font.bold: true
                    color: "#bfffffff"
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: hud.scalePixels >= 2 && hud.scalePixels <= hud.width - 80
                    width: visible ? hud.scalePixels : 0
                    height: 1
                    color: "#bfffffff"
                }
            }
            Text {
                objectName: "terrainHudRefreshRate"
                text: hud.refreshRate >= 0 ? qsTr("Refresh Rate: %1").arg(hud.refreshRate)
                                           : qsTr("Refresh Rate: --")
                font.family: "Courier New"
                font.pixelSize: 16
                font.bold: true
                color: "#bfffffff"
            }
        }
    }

}
