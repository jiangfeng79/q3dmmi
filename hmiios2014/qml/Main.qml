import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import HMIIOS 1.0
import "dialogs"
import "components"
import "panels"
import "window"

Item {
    id: root
    objectName: "mainRoot"
    readonly property var configuration: appConfig
    readonly property var buses: busInfo
    readonly property var flights: flightTracking
    readonly property var map: mapViewModel
    readonly property bool terrain3DSupported: terrain3DAvailable
    property bool terrain3DActive: false

    property bool layerPanelVisible: true
    property bool pendingRouteRequest: false
    property string pendingBusRequest: ""

    Theme {
        id: appTheme
        currentTheme: {
            const configuredTheme = appConfig.values["app.theme"]
            return configuredTheme === "light" || configuredTheme === "highContrast" ? configuredTheme : "dark"
        }
    }

    Rectangle {
        anchors.fill: parent
        color: appTheme.surfaceColor
    }

    function submitBusRequest(accountKey) {
        if (pendingRouteRequest)
            busInfo.fetchBusRoute(pendingBusRequest, accountKey)
        else
            busInfo.trackBusStop(pendingBusRequest, accountKey)
        controller.setStatusMessage(qsTr("Bus request sent"))
    }

    function terrainFailed(message) {
        console.error(message)
        controller.setStatusMessage(qsTr("Unable to generate 3D terrain: %1").arg(message))
        root.terrain3DActive = false
    }

    function continueBusRequest(value) {
        pendingRouteRequest = requestDialog.routeRequest
        pendingBusRequest = value
        const key = controller.savedAccountKey()
        if (key.length > 0)
            submitBusRequest(key)
        else
            accountDialog.openAccountRequest()
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_F) {
            controller.setFullscreenRequested(!controller.fullscreen)
            event.accepted = true
        } else if (event.key === Qt.Key_Escape && controller.fullscreen) {
            controller.setFullscreenRequested(false)
            event.accepted = true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TitleBar {
            theme: appTheme
        }

        AppMenuBar {
            theme: appTheme
            Layout.fillWidth: true
            onBusRouteRequested: requestDialog.openRequest(true)
            onBusTrackRequested: requestDialog.openRequest(false)
            onConfigurationRequested: configurationDialog.open()
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            SideToolbar {
                theme: appTheme
                layerPanelVisible: root.layerPanelVisible
                terrain3DAvailable: root.terrain3DSupported
                terrain3DActive: root.terrain3DActive
                terrainView: terrainLoader.item
                onLayerPanelToggled: function (visible) {
                    root.layerPanelVisible = visible
                }
                onTerrain3DToggled: function (active) {
                    root.terrain3DActive = active
                }
            }

            ColumnLayout {
                objectName: "mapContentColumn"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    MapRenderer {
                        id: mapViewport
                        objectName: "mapViewport"
                        anchors.fill: parent
                        clip: true
                        visible: !terrainLoader.active
                    }

                    LandUseLegend {
                        theme: appTheme
                        namePrefix: "map"
                        types: controller.mapLandUseTypes || []
                        visible: !terrainLoader.active && Math.floor(mapViewModel.displayMask / 64) % 2 !== 0 && types.length > 0 && parent.width > 330 && parent.height > 250
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 12
                        anchors.topMargin: 136  // below the map compass
                        height: Math.min(250, parent.height - anchors.topMargin - 12)

                        // Keep clicks and wheel events on the panel from panning or zooming the map.
                        MouseArea {
                            z: -1
                            anchors.fill: parent
                            acceptedButtons: Qt.AllButtons
                            onWheel: function (wheel) {
                                wheel.accepted = true
                            }
                        }
                    }

                    Loader {
                        id: terrainLoader
                        objectName: "terrain3DLoader"
                        anchors.fill: parent
                        active: root.terrain3DSupported && root.terrain3DActive
                        source: active ? "qrc:/qml3d/TerrainPreview.qml" : ""
                        onLoaded: {
                            if (item.terrainGenerationError.length > 0)
                                root.terrainFailed(item.terrainGenerationError)
                        }
                        onStatusChanged: {
                            if (status === Loader.Error) {
                                console.error("Unable to load the Qt Quick 3D preview")
                                controller.setStatusMessage(qsTr("Unable to load the 3D preview"))
                                root.terrain3DActive = false
                            }
                        }

                        Connections {
                            target: terrainLoader.item
                            ignoreUnknownSignals: true
                            function onTerrainError(message) {
                                root.terrainFailed(message)
                            }
                        }
                    }
                }

                BusArrivalsTable {
                    theme: appTheme
                }
            }

            MapFilterPanel {
                theme: appTheme
                visible: root.layerPanelVisible
            }
        }

        StatusBar {
            theme: appTheme
            renderFps: terrainLoader.active ? (terrainLoader.item ? terrainLoader.item.renderFps : -1) : controller.fps
        }
    }

    ResizeHandles {
        anchors.fill: parent
        z: 10
    }

    BusRequestDialog {
        id: requestDialog
        theme: appTheme
        onSubmitted: function (value) {
            root.continueBusRequest(value)
        }
    }

    AccountDialog {
        id: accountDialog
        theme: appTheme
        onKeySubmitted: function (key) {
            root.submitBusRequest(key)
        }
    }

    ConfigurationDialog {
        id: configurationDialog
        theme: appTheme
    }
}
