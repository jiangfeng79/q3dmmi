import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ThemedDialog {
    id: dialog

    signal keySubmitted(string key)

    title: qsTr("LTA DataMall Account Key")

    function openAccountRequest() {
        accountInput.text = ""
        accountError.text = ""
        open()
        accountInput.forceActiveFocus()
    }

    function saveAndContinue() {
        const key = accountInput.text.trim()
        if (!key) {
            accountError.text = qsTr("Enter an account key to continue.")
            return
        }
        if (!controller.saveAccountKey(key)) {
            accountError.text = controller.statusMessage || qsTr("Unable to save the account key.")
            return
        }
        close()
        keySubmitted(key)
    }

    contentItem: ColumnLayout {
        width: 420
        spacing: 8

        Label {
            Layout.fillWidth: true
            text: qsTr("Get your free access key from the LTA DataMall API request page.")
            wrapMode: Text.Wrap
        }
        DialogButton {
            objectName: "openDataMallButton"
            theme: dialog.theme
            text: qsTr("Open DataMall API page")
            minimumButtonWidth: 100
            minimumButtonHeight: 36
            padding: 6
            leftPadding: 12
            rightPadding: 12
            topPadding: 6
            bottomPadding: 6
            onClicked: Qt.openUrlExternally("https://datamall.lta.gov.sg/content/datamall/en/request-for-api.html")
        }
        Label {
            text: qsTr("Enter LTA DataMall Account Key:")
        }
        TextField {
            id: accountInput
            Layout.fillWidth: true
            echoMode: TextInput.Password
            selectByMouse: true
            onAccepted: dialog.saveAndContinue()
        }
        Label {
            id: accountError
            Layout.fillWidth: true
            color: dialog.theme.errorColor
            wrapMode: Text.Wrap
        }
    }

    footer: DialogFooter {
        DialogButton {
            objectName: "accountCancelButton"
            theme: dialog.theme
            text: qsTr("Cancel")
            onClicked: dialog.close()
        }
        DialogButton {
            objectName: "saveAccountButton"
            theme: dialog.theme
            text: qsTr("Save and Continue")
            onClicked: dialog.saveAndContinue()
        }
    }
}
