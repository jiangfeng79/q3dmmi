import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedDialog {
    id: dialog
    objectName: "busRequestDialog"
    property bool routeRequest: false

    signal submitted(string value)

    title: routeRequest ? qsTr("Bus route") : qsTr("Bus track")

    function openRequest(route) {
        routeRequest = route
        requestInput.text = ""
        requestError.text = ""
        open()
        requestInput.forceActiveFocus()
    }

    function submit() {
        const value = requestInput.text.trim()
        if (!value || !requestInput.acceptableInput) {
            requestError.text = routeRequest
                    ? qsTr("Enter a bus service using letters and digits.")
                    : qsTr("Enter a bus stop number using digits.")
            return
        }
        close()
        submitted(value)
    }

    contentItem: ColumnLayout {
        width: 360
        spacing: 8

        Label {
            text: dialog.routeRequest ? qsTr("Enter bus number:") : qsTr("Enter bus stop number:")
        }
        TextField {
            id: requestInput
            Layout.fillWidth: true
            selectByMouse: true
            validator: RegularExpressionValidator {
                regularExpression: dialog.routeRequest ? /^[A-Za-z0-9]+$/ : /^[0-9]+$/
            }
            onAccepted: dialog.submit()
        }
        Label {
            id: requestError
            Layout.fillWidth: true
            color: dialog.theme.errorColor
            wrapMode: Text.Wrap
        }
    }

    footer: DialogFooter {
        DialogButton {
            objectName: "requestCancelButton"
            theme: dialog.theme
            text: qsTr("Cancel")
            onClicked: dialog.close()
        }
        DialogButton {
            objectName: "requestSubmitButton"
            theme: dialog.theme
            text: qsTr("Request")
            onClicked: dialog.submit()
        }
    }
}
