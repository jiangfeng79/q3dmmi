import QtQml

QtObject {
    readonly property var configuration: appConfig
    readonly property var buses: busInfo
    readonly property var flights: flightTracking
    readonly property var map: mapViewModel
}
