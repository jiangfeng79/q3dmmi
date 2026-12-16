import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import HMIIOS 1.0
import "dialogs"
import "panels"
import "window"

Item {
    id: root
    objectName: "mainRoot"
    readonly property var configuration: appConfig
    readonly property var buses: busInfo
    readonly property var flights: flightTracking
    readonly property var map: mapViewModel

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

    function continueBusRequest(value) {
        pendingRouteRequest = requestDialog.routeRequest
        pendingBusRequest = value
        const key = controller.savedAccountKey()
        if (key.length > 0)
            submitBusRequest(key)
        else
            accountDialog.openAccountRequest()
    }

    Keys.onPressed: function(event) {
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
                onLayerPanelToggled: function(visible) { root.layerPanelVisible = visible }
            }

            ColumnLayout {
                objectName: "mapContentColumn"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                MapRenderer {
                    id: mapViewport
                    objectName: "mapViewport"
                    clip: true
                    Layout.fillWidth: true
                    Layout.fillHeight: true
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
        }
    }

    ResizeHandles {
        anchors.fill: parent
        z: 10
    }

    BusRequestDialog {
        id: requestDialog
        theme: appTheme
        onSubmitted: function(value) { root.continueBusRequest(value) }
    }

    AccountDialog {
        id: accountDialog
        theme: appTheme
        onKeySubmitted: function(key) { root.submitBusRequest(key) }
    }

    ConfigurationDialog {
        id: configurationDialog
        theme: appTheme
    }
}
