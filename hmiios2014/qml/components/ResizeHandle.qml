import QtQuick

MouseArea {
    property int edges: 0
    property int grip: 5

    z: 10
    enabled: !controller.fullscreen && !controller.maximized
    onPressed: controller.startWindowResize(edges)
}
