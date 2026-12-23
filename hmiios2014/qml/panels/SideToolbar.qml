import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ToolBar {
    id: toolbar
    objectName: "sideToolbar"
    required property var theme
    property bool layerPanelVisible: true
    property bool terrain3DAvailable: false
    property bool terrain3DActive: false
    property var terrainView: null

    signal layerPanelToggled(bool visible)
    signal terrain3DToggled(bool active)

    Layout.preferredWidth: 64
    Layout.minimumWidth: 56
    Layout.maximumWidth: 72
    Layout.fillHeight: true

    palette {
        window: theme.surfaceColor
        windowText: theme.textColor
        base: theme.panelColor
        alternateBase: theme.surfaceColor
        text: theme.textColor
        button: theme.controlColor
        buttonText: theme.textColor
        mid: theme.hoverColor
        highlight: theme.highlightColor
        highlightedText: theme.highlightedTextColor
    }

    Flickable {
        id: toolbarScroll
        anchors.fill: parent
        contentHeight: toolbarContents.height
        contentWidth: width
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: toolbarContents
            width: toolbarScroll.width
            height: Math.max(implicitHeight, toolbarScroll.height)
            spacing: 4

            IconToolButton {
                objectName: "fullscreenToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/fullscreen.svg"
                tip: qsTr("Fullscreen")
                onClicked: controller.setFullscreenRequested(true)
            }
            IconToolButton {
                objectName: "normalScreenToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/windowed.svg"
                tip: qsTr("Normal Screen")
                onClicked: controller.setFullscreenRequested(false)
            }
            IconToolButton {
                objectName: "centerMapToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/center-map.svg"
                tip: qsTr("Center Map")
                onClicked: controller.centerMap()
            }
            IconToolButton {
                objectName: "mapLayerFilterToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/layer-filter.svg"
                tip: qsTr("Map Layer Filter")
                checkable: true
                checked: toolbar.layerPanelVisible
                onClicked: toolbar.layerPanelToggled(checked)
            }
            ToolSeparator {
                Layout.fillWidth: true
                orientation: Qt.Horizontal
            }
            IconToolButton {
                objectName: "selectToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/select.svg"
                tip: qsTr("Select")
                checkable: true
                checked: mapViewModel.mapOperationMode === 1
                onClicked: appConfig.setValue("display", "mapOpMode", "1")
            }
            IconToolButton {
                objectName: "eblToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/ebl.svg"
                tip: qsTr("EBL")
                checkable: true
                checked: mapViewModel.mapOperationMode === 2
                onClicked: appConfig.setValue("display", "mapOpMode", "2")
            }
            ToolSeparator {
                Layout.fillWidth: true
                orientation: Qt.Horizontal
            }
            IconToolButton {
                objectName: "autoZoomToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/auto-zoom.svg"
                tip: qsTr("Auto Zoom")
                checkable: true
                checked: mapViewModel.autoZoom
                onClicked: appConfig.setValue("display", "autoZoom", checked ? "true" : "false")
            }
            IconToolButton {
                objectName: "autoSwingToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/auto-swing.svg"
                tip: qsTr("Auto Swing")
                checkable: true
                checked: mapViewModel.autoSwing
                onClicked: appConfig.setValue("display", "autoSwing", checked ? "true" : "false")
            }
            IconToolButton {
                objectName: "shaderToysToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/shader-toys.svg"
                tip: qsTr("Shader Toys")
                checkable: true
                checked: mapViewModel.shaderToys
                onClicked: appConfig.setValue("display", "shaderToys", checked ? "true" : "false")
            }
            IconToolButton {
                objectName: "terrain3DToolButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/terrain-3d.svg"
                tip: qsTr("3D terrain preview")
                visible: toolbar.terrain3DAvailable
                checkable: true
                checked: toolbar.terrain3DActive
                onClicked: toolbar.terrain3DToggled(checked)
            }
            ToolSeparator {
                Layout.fillWidth: true
                orientation: Qt.Horizontal
                visible: toolbar.terrain3DActive && toolbar.terrainView !== null
            }
            IconToolButton {
                objectName: "terrainWireframeToggle"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/terrain-wireframe.svg"
                tip: qsTr("Wireframe")
                visible: toolbar.terrain3DActive && toolbar.terrainView !== null
                checkable: true
                checked: toolbar.terrainView ? toolbar.terrainView.wireframe : false
                onClicked: toolbar.terrainView.wireframe = checked
            }
            IconToolButton {
                objectName: "terrainPerspectiveToggle"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/terrain-perspective.svg"
                tip: qsTr("Perspective")
                visible: toolbar.terrain3DActive && toolbar.terrainView !== null
                checkable: true
                checked: toolbar.terrainView ? toolbar.terrainView.perspective : false
                onClicked: toolbar.terrainView.perspective = checked
            }
            IconToolButton {
                objectName: "terrainResetButton"
                theme: toolbar.theme
                icon.source: "qrc:/hmiios2014/toolbar/terrain-reset.svg"
                tip: qsTr("Reset")
                visible: toolbar.terrain3DActive && toolbar.terrainView !== null
                onClicked: toolbar.terrainView.resetCamera()
            }
            Item {
                Layout.fillHeight: true
            }
        }
    }
}
