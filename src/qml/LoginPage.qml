// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

FormCard.FormCardPage {
    id: page

    property bool canCancel: false
    property string error: ""

    title: i18nc("@title", "Add a gomuks account")

    function submit() {
        if (!submitButton.enabled) {
            return
        }
        page.error = ""
        AccountManager.login(serverField.text, usernameField.text, passwordField.text)
    }

    Connections {
        target: AccountManager
        function onLoginFailed(message) {
            page.error = message
        }
    }

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "About kmuks")
            icon.name: "help-about"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: applicationWindow().showAbout()
        }
    ]

    Kirigami.Icon {
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Kirigami.Units.gridUnit * 2
        implicitWidth: Kirigami.Units.iconSizes.enormous
        implicitHeight: Kirigami.Units.iconSizes.enormous
        source: "qrc:/icons/pt.aguiarvieira.kmuks.svg"
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "gomuks backend")
    }

    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18n("kmuks connects to a gomuks you run. Use the address and the web login of your gomuks; it should already be logged in to Matrix.")
            textItem.wrapMode: Text.Wrap
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextFieldDelegate {
            id: serverField
            label: i18nc("@label:textbox", "Server address")
            placeholderText: "https://gomuks.example.com"
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
            enabled: !AccountManager.busy
            onAccepted: usernameField.forceActiveFocus()
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextFieldDelegate {
            id: usernameField
            label: i18nc("@label:textbox", "Username")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            enabled: !AccountManager.busy
            onAccepted: passwordField.forceActiveFocus()
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormPasswordFieldDelegate {
            id: passwordField
            label: i18nc("@label:textbox", "Password")
            enabled: !AccountManager.busy
            onAccepted: page.submit()
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormButtonDelegate {
            id: submitButton
            text: AccountManager.busy ? i18nc("@action:button", "Connecting…") : i18nc("@action:button", "Connect")
            icon.name: "go-next"
            enabled: !AccountManager.busy && serverField.text.length > 0 && usernameField.text.length > 0 && passwordField.text.length > 0
            onClicked: page.submit()
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 30
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Kirigami.Units.largeSpacing
        type: Kirigami.MessageType.Error
        text: page.error
        visible: page.error.length > 0
        showCloseButton: true
    }

    FormCard.FormCard {
        visible: page.canCancel
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Cancel")
            icon.name: "dialog-cancel"
            onClicked: applicationWindow().pageStack.layers.pop()
        }
    }

    Component.onCompleted: serverField.forceActiveFocus()
}
