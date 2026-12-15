import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "mainRoot"
    readonly property var configuration: appConfig
    readonly property var buses: busInfo
    readonly property var flights: flightTracking
    readonly property var map: mapViewModel
    readonly property color surfaceColor: "#202a33"
    readonly property color panelColor: "#101820"
    readonly property color controlColor: "#283541"
    readonly property color textColor: "#e6edf3"
    readonly property color highlightColor: "#2878b5"

    property bool layerPanelVisible: true
    property bool pendingRouteRequest: false
    property string pendingBusRequest: ""
    property int openPopupCount: 0
    property var layerFilters: [
        { key: "land", label: qsTr("Land") },
        { key: "waterArea", label: qsTr("Water Area") },
        { key: "landUsage", label: qsTr("Land Usage") },
        { key: "buildings", label: qsTr("Buildings") },
        { key: "places", label: qsTr("Places") },
        { key: "motorWays", label: qsTr("Motor Ways") },
        { key: "railways", label: qsTr("Railways") },
        { key: "mainRoads", label: qsTr("Main Roads") },
        { key: "minorRoads", label: qsTr("Minor Roads") },
        { key: "airWays", label: qsTr("Aero Ways") },
        { key: "amenities", label: qsTr("Amenities") },
        { key: "manMade", label: qsTr("Man Made") },
        { key: "flights", label: qsTr("Flights") },
        { key: "busRoutes", label: qsTr("Bus Routes") },
        { key: "busTracks", label: qsTr("Bus Tracks") }
    ]

    function popupOpened() {
        openPopupCount += 1
        controller.setMapOverlaySuppressed(true)
    }

    function popupClosed() {
        openPopupCount = Math.max(0, openPopupCount - 1)
        controller.setMapOverlaySuppressed(openPopupCount > 0)
    }

    function openBusRequest(routeRequest) {
        pendingRouteRequest = routeRequest
        requestInput.text = ""
        requestError.text = ""
        requestDialog.open()
        requestInput.forceActiveFocus()
    }

    function submitBusRequest(accountKey) {
        if (pendingRouteRequest)
            busInfo.fetchBusRoute(pendingBusRequest, accountKey)
        else
            busInfo.trackBusStop(pendingBusRequest, accountKey)
        controller.setStatusMessage(qsTr("Bus request sent"))
    }

    function continueBusRequest() {
        const value = requestInput.text.trim()
        if (!value || !requestInput.acceptableInput) {
            requestError.text = pendingRouteRequest
                    ? qsTr("Enter a bus service using letters and digits.")
                    : qsTr("Enter a bus stop number using digits.")
            return
        }

        pendingBusRequest = value
        requestDialog.close()
        const key = controller.savedAccountKey()
        if (key.length > 0)
            submitBusRequest(key)
        else {
            accountInput.text = ""
            accountError.text = ""
            accountDialog.open()
            accountInput.forceActiveFocus()
        }
    }

    function formatArrival(estimatedArrival) {
        if (!estimatedArrival)
            return "-"

        const date = new Date(estimatedArrival)
        if (isNaN(date.getTime()))
            return estimatedArrival

        const time = Qt.formatDateTime(date, "HH:mm")
        const minutes = Math.ceil((date.getTime() - Date.now()) / 60000)
        if (minutes < 0)
            return time + " (" + qsTr("now") + ")"
        return time + " (" + qsTr("in %1 min").arg(minutes) + ")"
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

        MenuBar {
            Layout.fillWidth: true
            palette {
                window: root.surfaceColor
                windowText: root.textColor
                base: root.panelColor
                alternateBase: root.surfaceColor
                text: root.textColor
                button: root.controlColor
                buttonText: root.textColor
                highlight: root.highlightColor
                highlightedText: "#ffffff"
            }

            Menu {
                objectName: "windowMenu"
                title: qsTr("Window")
                onAboutToShow: root.popupOpened()
                onClosed: root.popupClosed()
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }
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

            Menu {
                title: qsTr("Bus")
                onAboutToShow: root.popupOpened()
                onClosed: root.popupClosed()
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }
                MenuItem {
                    text: qsTr("Bus route")
                    onTriggered: root.openBusRequest(true)
                }
                MenuItem {
                    text: qsTr("Bus track")
                    onTriggered: root.openBusRequest(false)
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

            Menu {
                title: qsTr("Gfx Effect")
                onAboutToShow: root.popupOpened()
                onClosed: root.popupClosed()
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }
                MenuItem {
                    text: qsTr("Auto Zoom")
                    checkable: true
                    checked: mapViewModel.autoZoom
                    onTriggered: appConfig.setValue("display", "autoZoom", checked ? "true" : "false")
                }
                MenuItem {
                    text: qsTr("Auto Swing")
                    checkable: true
                    checked: mapViewModel.autoSwing
                    onTriggered: appConfig.setValue("display", "autoSwing", checked ? "true" : "false")
                }
                MenuItem {
                    text: qsTr("Shader Toys")
                    checkable: true
                    checked: mapViewModel.shaderToys
                    onTriggered: appConfig.setValue("display", "shaderToys", checked ? "true" : "false")
                }
            }

            Menu {
                title: qsTr("Language")
                onAboutToShow: root.popupOpened()
                onClosed: root.popupClosed()
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }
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

            Menu {
                title: qsTr("Debug")
                onAboutToShow: root.popupOpened()
                onClosed: root.popupClosed()
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }
                MenuItem {
                    text: qsTr("Vsync")
                    checkable: true
                    checked: controller.vsyncEnabled
                    onTriggered: controller.setVsyncEnabled(checked)
                }
            }
        }

        ToolBar {
            Layout.fillWidth: true
            palette {
                window: root.surfaceColor
                windowText: root.textColor
                base: root.panelColor
                alternateBase: root.surfaceColor
                text: root.textColor
                button: root.controlColor
                buttonText: root.textColor
                highlight: root.highlightColor
                highlightedText: "#ffffff"
            }

            RowLayout {
                anchors.fill: parent
                spacing: 4

                ToolButton {
                    text: qsTr("Fullscreen")
                    onClicked: controller.setFullscreenRequested(true)
                }
                ToolButton {
                    text: qsTr("Normal Screen")
                    onClicked: controller.setFullscreenRequested(false)
                }
                ToolButton {
                    text: qsTr("Center Map")
                    onClicked: controller.centerMap()
                }
                ToolButton {
                    text: qsTr("Map Layer Filter")
                    checkable: true
                    checked: root.layerPanelVisible
                    onClicked: root.layerPanelVisible = checked
                }
                ToolSeparator {}
                ToolButton {
                    text: qsTr("Select")
                    checkable: true
                    checked: mapViewModel.mapOperationMode === 1
                    onClicked: appConfig.setValue("display", "mapOpMode", "1")
                }
                ToolButton {
                    text: qsTr("EBL")
                    checkable: true
                    checked: mapViewModel.mapOperationMode === 2
                    onClicked: appConfig.setValue("display", "mapOpMode", "2")
                }
                ToolSeparator {}
                CheckBox {
                    text: qsTr("Auto Zoom")
                    checked: mapViewModel.autoZoom
                    onClicked: appConfig.setValue("display", "autoZoom", checked ? "true" : "false")
                }
                CheckBox {
                    text: qsTr("Auto Swing")
                    checked: mapViewModel.autoSwing
                    onClicked: appConfig.setValue("display", "autoSwing", checked ? "true" : "false")
                }
                CheckBox {
                    text: qsTr("Shader Toys")
                    checked: mapViewModel.shaderToys
                    onClicked: appConfig.setValue("display", "shaderToys", checked ? "true" : "false")
                }
                Item { Layout.fillWidth: true }
            }
        }

        RowLayout {
            objectName: "arrivalHeaderRow"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Frame {
                visible: root.layerPanelVisible
                Layout.preferredWidth: 210
                Layout.fillHeight: true
                padding: 8
                palette {
                    window: root.surfaceColor
                    windowText: root.textColor
                    base: root.panelColor
                    alternateBase: root.surfaceColor
                    text: root.textColor
                    button: root.controlColor
                    buttonText: root.textColor
                    highlight: root.highlightColor
                    highlightedText: "#ffffff"
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    Label {
                        text: qsTr("Map Filter")
                        font.bold: true
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        ColumnLayout {
                            width: parent.width
                            spacing: 2

                            Repeater {
                                model: root.layerFilters

                                delegate: CheckBox {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    tristate: true
                                    checkState: {
                                        const mask = mapViewModel.displayMask
                                        return controller.displayGroupState(modelData.key)
                                    }
                                    onClicked: controller.setDisplayGroup(modelData.key, checkState)
                                }
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Item {
                    id: mapViewport
                    objectName: "mapViewport"
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Rectangle {
                        anchors.fill: parent
                        color: "#101820"
                    }
                    Label {
                        anchors.centerIn: parent
                        text: qsTr("Map renderer")
                        color: "#d8e2eb"
                    }
                }

                Frame {
                    visible: busInfo.arrivals.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? 190 : 0
                    padding: 6
                    palette {
                        window: root.surfaceColor
                        windowText: root.textColor
                        base: root.panelColor
                        alternateBase: root.surfaceColor
                        text: root.textColor
                        button: root.controlColor
                        buttonText: root.textColor
                        highlight: root.highlightColor
                        highlightedText: "#ffffff"
                    }

                    ColumnLayout {
                        id: arrivalsTable
                        anchors.fill: parent
                        spacing: 4
                        readonly property real serviceColumnWidth: 70
                        readonly property real columnSpacing: 8
                        readonly property real timeColumnWidth:
                            Math.max(0, (width - serviceColumnWidth - columnSpacing * 3) / 3)

                        Label {
                            text: busInfo.currentStopCode.length > 0
                                  ? qsTr("Bus Arrival Times - Stop %1").arg(busInfo.currentStopCode)
                                  : qsTr("Bus Arrival Times")
                            font.bold: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: arrivalsTable.columnSpacing
                            Label {
                                objectName: "arrivalHeaderService"
                                text: qsTr("Service")
                                Layout.preferredWidth: arrivalsTable.serviceColumnWidth
                                Layout.minimumWidth: arrivalsTable.serviceColumnWidth
                                Layout.maximumWidth: arrivalsTable.serviceColumnWidth
                                font.bold: true
                            }
                            Label {
                                objectName: "arrivalHeaderFirst"
                                text: qsTr("1st Bus")
                                Layout.fillWidth: true
                                Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                Layout.minimumWidth: 0
                                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                font.bold: true
                            }
                            Label {
                                objectName: "arrivalHeaderSecond"
                                text: qsTr("2nd Bus")
                                Layout.fillWidth: true
                                Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                Layout.minimumWidth: 0
                                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                font.bold: true
                            }
                            Label {
                                objectName: "arrivalHeaderThird"
                                text: qsTr("3rd Bus")
                                Layout.fillWidth: true
                                Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                Layout.minimumWidth: 0
                                Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                font.bold: true
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            ColumnLayout {
                                width: parent.width
                                spacing: 2

                                Repeater {
                                    model: busInfo.arrivals

                                    delegate: RowLayout {
                                        objectName: "arrivalDataRow"
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: arrivalsTable.columnSpacing
                                        Label {
                                            objectName: "arrivalDataService"
                                            text: modelData.serviceNo
                                            Layout.preferredWidth: arrivalsTable.serviceColumnWidth
                                            Layout.minimumWidth: arrivalsTable.serviceColumnWidth
                                            Layout.maximumWidth: arrivalsTable.serviceColumnWidth
                                        }
                                        Label {
                                            objectName: "arrivalDataFirst"
                                            text: root.formatArrival(modelData.nextBus.estimatedArrival)
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                            Layout.minimumWidth: 0
                                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                        }
                                        Label {
                                            objectName: "arrivalDataSecond"
                                            text: root.formatArrival(modelData.nextBus2.estimatedArrival)
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                            Layout.minimumWidth: 0
                                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                        }
                                        Label {
                                            objectName: "arrivalDataThird"
                                            text: root.formatArrival(modelData.nextBus3.estimatedArrival)
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: arrivalsTable.timeColumnWidth
                                            Layout.minimumWidth: 0
                                            Layout.maximumWidth: arrivalsTable.timeColumnWidth
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 28
            color: "#202a33"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10

                Label {
                    Layout.fillWidth: true
                    text: controller.statusMessage
                    color: root.textColor
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("FPS: %1").arg(controller.fps)
                    color: root.textColor
                }
            }
        }
    }

    Dialog {
        id: requestDialog
        objectName: "busRequestDialog"
        modal: true
        title: root.pendingRouteRequest ? qsTr("Bus route") : qsTr("Bus track")
        standardButtons: Dialog.NoButton
        anchors.centerIn: parent
        onAboutToShow: root.popupOpened()
        onClosed: root.popupClosed()
        palette {
            window: root.surfaceColor
            windowText: root.textColor
            base: root.panelColor
            alternateBase: root.surfaceColor
            text: root.textColor
            button: root.controlColor
            buttonText: root.textColor
            highlight: root.highlightColor
            highlightedText: "#ffffff"
        }

        contentItem: ColumnLayout {
            width: 360
            spacing: 8

            Label {
                text: root.pendingRouteRequest ? qsTr("Enter bus number:") : qsTr("Enter bus stop number:")
            }
            TextField {
                id: requestInput
                Layout.fillWidth: true
                selectByMouse: true
                validator: RegularExpressionValidator {
                    regularExpression: root.pendingRouteRequest ? /^[A-Za-z0-9]+$/ : /^[0-9]+$/
                }
                onAccepted: root.continueBusRequest()
            }
            Label {
                id: requestError
                Layout.fillWidth: true
                color: "#ff9b9b"
                wrapMode: Text.Wrap
            }
        }

        footer: Item {
            implicitWidth: requestActions.implicitWidth + 24
            implicitHeight: requestActions.implicitHeight + 24

            RowLayout {
                id: requestActions
                anchors.fill: parent
                anchors.margins: 12
                spacing: 12
                Item { Layout.fillWidth: true }
                Button {
                    id: requestCancelButton
                    objectName: "requestCancelButton"
                    text: qsTr("Cancel")
                    padding: 10
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 10
                    bottomPadding: 10
                    onClicked: requestDialog.close()
                    contentItem: Text {
                        text: requestCancelButton.text
                        font: requestCancelButton.font
                        color: root.textColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        implicitWidth: 112
                        implicitHeight: 40
                        color: requestCancelButton.down ? root.highlightColor
                              : requestCancelButton.hovered ? "#354652" : root.controlColor
                        border.color: "#52616d"
                        radius: 3
                    }
                }
                Button {
                    id: requestSubmitButton
                    objectName: "requestSubmitButton"
                    text: qsTr("Request")
                    padding: 10
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 10
                    bottomPadding: 10
                    onClicked: root.continueBusRequest()
                    contentItem: Text {
                        text: requestSubmitButton.text
                        font: requestSubmitButton.font
                        color: root.textColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        implicitWidth: 112
                        implicitHeight: 40
                        color: requestSubmitButton.down ? root.highlightColor
                              : requestSubmitButton.hovered ? "#354652" : root.controlColor
                        border.color: "#52616d"
                        radius: 3
                    }
                }
            }
        }
    }

    Dialog {
        id: accountDialog
        modal: true
        title: qsTr("LTA DataMall Account Key")
        standardButtons: Dialog.NoButton
        anchors.centerIn: parent
        onAboutToShow: root.popupOpened()
        onClosed: root.popupClosed()
        palette {
            window: root.surfaceColor
            windowText: root.textColor
            base: root.panelColor
            alternateBase: root.surfaceColor
            text: root.textColor
            button: root.controlColor
            buttonText: root.textColor
            highlight: root.highlightColor
            highlightedText: "#ffffff"
        }

        contentItem: ColumnLayout {
            width: 420
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: qsTr("Get your free access key from the LTA DataMall API request page.")
                wrapMode: Text.Wrap
            }
            Button {
                id: openDataMallButton
                objectName: "openDataMallButton"
                text: qsTr("Open DataMall API page")
                onClicked: Qt.openUrlExternally("https://datamall.lta.gov.sg/content/datamall/en/request-for-api.html")
                contentItem: Text {
                    text: openDataMallButton.text
                    font: openDataMallButton.font
                    color: root.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    implicitWidth: 100
                    implicitHeight: 36
                    color: openDataMallButton.down ? root.highlightColor
                          : openDataMallButton.hovered ? "#354652" : root.controlColor
                    border.color: "#52616d"
                    radius: 3
                }
            }
            Label {
                text: qsTr("Enter LTA DataMall Account Key:")
            }
            TextField {
                id: accountInput
                Layout.fillWidth: true
                echoMode: TextInput.Password
                selectByMouse: true
                onAccepted: root.saveAccountKeyAndContinue()
            }
            Label {
                id: accountError
                Layout.fillWidth: true
                color: "#ff9b9b"
                wrapMode: Text.Wrap
            }
        }

        footer: Item {
            implicitWidth: accountActions.implicitWidth + 24
            implicitHeight: accountActions.implicitHeight + 24

            RowLayout {
                id: accountActions
                anchors.fill: parent
                anchors.margins: 12
                spacing: 12
                Item { Layout.fillWidth: true }
                Button {
                    id: accountCancelButton
                    objectName: "accountCancelButton"
                    text: qsTr("Cancel")
                    padding: 10
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 10
                    bottomPadding: 10
                    onClicked: accountDialog.close()
                    contentItem: Text {
                        text: accountCancelButton.text
                        font: accountCancelButton.font
                        color: root.textColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        implicitWidth: 112
                        implicitHeight: 40
                        color: accountCancelButton.down ? root.highlightColor
                              : accountCancelButton.hovered ? "#354652" : root.controlColor
                        border.color: "#52616d"
                        radius: 3
                    }
                }
                Button {
                    id: saveAccountButton
                    objectName: "saveAccountButton"
                    text: qsTr("Save and Continue")
                    padding: 10
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 10
                    bottomPadding: 10
                    onClicked: root.saveAccountKeyAndContinue()
                    contentItem: Text {
                        text: saveAccountButton.text
                        font: saveAccountButton.font
                        color: root.textColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        implicitWidth: 112
                        implicitHeight: 40
                        color: saveAccountButton.down ? root.highlightColor
                              : saveAccountButton.hovered ? "#354652" : root.controlColor
                        border.color: "#52616d"
                        radius: 3
                    }
                }
            }
        }
    }

    function saveAccountKeyAndContinue() {
        const key = accountInput.text.trim()
        if (!key) {
            accountError.text = qsTr("Enter an account key to continue.")
            return
        }
        if (!controller.saveAccountKey(key)) {
            accountError.text = controller.statusMessage || qsTr("Unable to save the account key.")
            return
        }
        accountDialog.close()
        submitBusRequest(key)
    }
}
