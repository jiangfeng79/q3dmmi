import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.ScrollBar {
    id: control
    required property var theme
    required property Flickable flickable
    required property real scrollStep

    implicitWidth: 18
    implicitHeight: 18
    topPadding: vertical ? 18 : 2
    bottomPadding: vertical ? 18 : 2
    leftPadding: vertical ? 2 : 18
    rightPadding: vertical ? 2 : 18

    background: Rectangle {
        color: "transparent"
        border.width: 0
    }
    contentItem: Rectangle {
        implicitWidth: 8
        implicitHeight: 8
        radius: width / 2
        color: control.pressed ? control.theme.scrollbarPressedColor
              : control.hovered ? control.theme.scrollbarHoveredColor : control.theme.scrollbarThumbColor
    }

    ScrollArrowButton {
        objectName: "scrollBarDecreaseButton"
        parent: control
        anchors.top: parent.top
        anchors.left: parent.left
        theme: control.theme
        glyph: control.vertical ? "\u25B2" : "\u25C0"
        enabled: control.vertical ? !control.flickable.atYBeginning : !control.flickable.atXBeginning
        onClicked: {
            if (control.vertical) {
                control.flickable.contentY =
                    Math.max(control.flickable.originY - control.flickable.topMargin,
                             control.flickable.contentY - control.scrollStep)
            } else {
                control.flickable.contentX =
                    Math.max(control.flickable.originX - control.flickable.leftMargin,
                             control.flickable.contentX - control.scrollStep)
            }
        }
    }

    ScrollArrowButton {
        objectName: "scrollBarIncreaseButton"
        parent: control
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        theme: control.theme
        glyph: control.vertical ? "\u25BC" : "\u25B6"
        enabled: control.vertical ? !control.flickable.atYEnd : !control.flickable.atXEnd
        onClicked: {
            if (control.vertical) {
                control.flickable.contentY =
                    Math.min(control.flickable.originY + Math.max(-control.flickable.topMargin,
                             control.flickable.contentHeight + control.flickable.bottomMargin - control.flickable.height),
                             control.flickable.contentY + control.scrollStep)
            } else {
                control.flickable.contentX =
                    Math.min(control.flickable.originX + Math.max(-control.flickable.leftMargin,
                             control.flickable.contentWidth + control.flickable.rightMargin - control.flickable.width),
                             control.flickable.contentX + control.scrollStep)
            }
        }
    }
}
