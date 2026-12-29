import QtQuick
import "../components"

Item {
    id: handles

    ResizeHandle {
        objectName: "leftResizeHandle"
        edges: Qt.LeftEdge
        anchors {
            left: parent.left
            top: parent.top
            bottom: parent.bottom
        }
        width: grip
        cursorShape: Qt.SizeHorCursor
    }

    ResizeHandle {
        objectName: "rightResizeHandle"
        edges: Qt.RightEdge
        anchors {
            right: parent.right
            top: parent.top
            bottom: parent.bottom
        }
        width: grip
        cursorShape: Qt.SizeHorCursor
    }

    ResizeHandle {
        objectName: "topResizeHandle"
        edges: Qt.TopEdge
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        height: grip
        cursorShape: Qt.SizeVerCursor
    }

    ResizeHandle {
        objectName: "bottomResizeHandle"
        edges: Qt.BottomEdge
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
        }
        height: grip
        cursorShape: Qt.SizeVerCursor
    }

    ResizeHandle {
        objectName: "topLeftResizeHandle"
        edges: Qt.TopEdge | Qt.LeftEdge
        z: 11
        anchors {
            left: parent.left
            top: parent.top
        }
        width: 10
        height: 10
        cursorShape: Qt.SizeFDiagCursor
    }

    ResizeHandle {
        objectName: "topRightResizeHandle"
        edges: Qt.TopEdge | Qt.RightEdge
        z: 11
        anchors {
            right: parent.right
            top: parent.top
        }
        width: 10
        height: 10
        cursorShape: Qt.SizeBDiagCursor
    }

    ResizeHandle {
        objectName: "bottomLeftResizeHandle"
        edges: Qt.BottomEdge | Qt.LeftEdge
        z: 11
        anchors {
            left: parent.left
            bottom: parent.bottom
        }
        width: 10
        height: 10
        cursorShape: Qt.SizeBDiagCursor
    }

    ResizeHandle {
        objectName: "bottomRightResizeHandle"
        edges: Qt.BottomEdge | Qt.RightEdge
        z: 11
        anchors {
            right: parent.right
            bottom: parent.bottom
        }
        width: 10
        height: 10
        cursorShape: Qt.SizeFDiagCursor
    }
}
