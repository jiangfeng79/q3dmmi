import QtQuick
import QtQuick.Controls
import "../components"

MenuBar {
    id: menuBar
    required property var theme

    signal busRouteRequested
    signal busTrackRequested
    signal configurationRequested

    function setTerrainAntialiasing(mode) {
        if (!appConfig.setValue("display", "terrainAntialiasing", String(mode))) {
            console.warn("Unable to change 3D antialiasing")
            controller.setStatusMessage(qsTr("Unable to change 3D antialiasing"))
        }
    }

    ButtonGroup {
        id: antialiasingGroup
    }

    palette {
        window: theme.surfaceColor
        windowText: theme.textColor
        base: theme.panelColor
        alternateBase: theme.surfaceColor
        text: theme.textColor
        button: theme.controlColor
        buttonText: theme.textColor
        highlight: theme.highlightColor
        highlightedText: theme.highlightedTextColor
    }

    ThemedMenu {
        objectName: "windowMenu"
        theme: menuBar.theme
        title: qsTr("Window")
        MenuItem {
            text: qsTr("Fullscreen")
            onTriggered: controller.setFullscreenRequested(true)
        }
        MenuItem {
            text: qsTr("Normal Screen")
            onTriggered: controller.setFullscreenRequested(false)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Exit")
            onTriggered: controller.exitApplication()
        }
    }

    ThemedMenu {
        theme: menuBar.theme
        title: qsTr("Bus")
        MenuItem {
            text: qsTr("Bus route")
            onTriggered: menuBar.busRouteRequested()
        }
        MenuItem {
            text: qsTr("Bus track")
            onTriggered: menuBar.busTrackRequested()
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Clear bus info")
            onTriggered: {
                busInfo.clearBusInfo()
                controller.setStatusMessage(qsTr("Cleared all bus routes and tracks"))
            }
        }
    }

    ThemedMenu {
        objectName: "gfxEffectMenu"
        theme: menuBar.theme
        title: qsTr("Gfx Effect")
        MenuItem {
            objectName: "autoZoomMenuItem"
            text: qsTr("Auto Zoom")
            checkable: true
            checked: mapViewModel.autoZoom
            onTriggered: appConfig.setValue("display", "autoZoom", checked ? "true" : "false")
        }
        MenuItem {
            objectName: "autoSwingMenuItem"
            text: qsTr("Auto Swing")
            checkable: true
            checked: mapViewModel.autoSwing
            onTriggered: appConfig.setValue("display", "autoSwing", checked ? "true" : "false")
        }
        MenuItem {
            objectName: "shaderToysMenuItem"
            text: qsTr("Shader Toys")
            checkable: true
            checked: mapViewModel.shaderToys
            onTriggered: appConfig.setValue("display", "shaderToys", checked ? "true" : "false")
        }
        MenuItem {
            objectName: "terrainWavesMenuItem"
            text: qsTr("3D Sea Waves")
            enabled: terrain3DAvailable
            checkable: true
            checked: appConfig.values["display.terrainWaves"] === "true"
            onTriggered: {
                if (!appConfig.setValue("display", "terrainWaves", checked ? "true" : "false")) {
                    console.warn("Unable to change 3D sea waves")
                    controller.setStatusMessage(qsTr("Unable to change 3D sea waves"))
                }
            }
        }
        MenuItem {
            objectName: "terrainAmbientOcclusionMenuItem"
            text: qsTr("3D Ambient Occlusion")
            enabled: terrain3DAvailable
            checkable: true
            checked: appConfig.values["display.terrainAmbientOcclusion"] === "true"
            onTriggered: {
                if (!appConfig.setValue("display", "terrainAmbientOcclusion", checked ? "true" : "false")) {
                    console.warn("Unable to change 3D ambient occlusion")
                    controller.setStatusMessage(qsTr("Unable to change 3D ambient occlusion"))
                }
            }
        }
        ThemedMenu {
            objectName: "terrainAntialiasingMenu"
            theme: menuBar.theme
            title: qsTr("3D Antialiasing")
            enabled: terrain3DAvailable
            MenuItem {
                objectName: "terrainAntialiasingOff"
                text: qsTr("Off")
                checkable: true
                ButtonGroup.group: antialiasingGroup
                checked: Number(appConfig.values["display.terrainAntialiasing"]) === 0
                onTriggered: menuBar.setTerrainAntialiasing(0)
            }
            MenuItem {
                objectName: "terrainAntialiasingFxaa"
                text: qsTr("FXAA")
                checkable: true
                ButtonGroup.group: antialiasingGroup
                checked: Number(appConfig.values["display.terrainAntialiasing"]) === 1
                onTriggered: menuBar.setTerrainAntialiasing(1)
            }
            MenuItem {
                objectName: "terrainAntialiasing2x"
                text: qsTr("MSAA 2x")
                checkable: true
                ButtonGroup.group: antialiasingGroup
                checked: Number(appConfig.values["display.terrainAntialiasing"]) === 2
                onTriggered: menuBar.setTerrainAntialiasing(2)
            }
            MenuItem {
                objectName: "terrainAntialiasing4x"
                text: qsTr("MSAA 4x")
                checkable: true
                ButtonGroup.group: antialiasingGroup
                checked: Number(appConfig.values["display.terrainAntialiasing"]) === 4
                onTriggered: menuBar.setTerrainAntialiasing(4)
            }
            MenuItem {
                objectName: "terrainAntialiasing8x"
                text: qsTr("MSAA 8x")
                checkable: true
                ButtonGroup.group: antialiasingGroup
                checked: Number(appConfig.values["display.terrainAntialiasing"]) === 8
                onTriggered: menuBar.setTerrainAntialiasing(8)
            }
        }
    }

    ThemedMenu {
        theme: menuBar.theme
        title: qsTr("Language")
        MenuItem {
            text: qsTr("Chinese")
            checkable: true
            checked: appConfig.values["app.language"] === "zh"
            onTriggered: appConfig.setValue("app", "language", "zh")
        }
        MenuItem {
            text: qsTr("English")
            checkable: true
            checked: appConfig.values["app.language"] !== "zh"
            onTriggered: appConfig.setValue("app", "language", "en")
        }
    }

    ThemedMenu {
        objectName: "themeMenu"
        theme: menuBar.theme
        title: qsTr("Theme")
        MenuItem {
            objectName: "darkThemeMenuItem"
            text: qsTr("Dark")
            checkable: true
            checked: menuBar.theme.currentTheme === "dark"
            onTriggered: appConfig.setValue("app", "theme", "dark")
        }
        MenuItem {
            objectName: "lightThemeMenuItem"
            text: qsTr("Light")
            checkable: true
            checked: menuBar.theme.currentTheme === "light"
            onTriggered: appConfig.setValue("app", "theme", "light")
        }
        MenuItem {
            objectName: "highContrastThemeMenuItem"
            text: qsTr("High Contrast")
            checkable: true
            checked: menuBar.theme.currentTheme === "highContrast"
            onTriggered: appConfig.setValue("app", "theme", "highContrast")
        }
    }

    ThemedMenu {
        objectName: "debugMenu"
        theme: menuBar.theme
        title: qsTr("Debug")
        MenuItem {
            objectName: "vsyncMenuItem"
            text: qsTr("Vsync")
            checkable: true
            checked: controller.vsyncEnabled
            onTriggered: controller.setVsyncEnabled(checked)
        }
        MenuItem {
            objectName: "configurationMenuItem"
            text: qsTr("Configuration Database")
            onTriggered: menuBar.configurationRequested()
        }
    }
}
