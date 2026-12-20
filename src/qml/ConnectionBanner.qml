// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** What's wrong (or still happening) with an account's connection, above its room list. */
ColumnLayout {
    id: banner

    required property Account account

    spacing: 0

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        position: Kirigami.InlineMessage.Position.Header
        visible: banner.account.needsPassword
        type: Kirigami.MessageType.Error
        text: banner.account.connectionError.length > 0
              ? i18n("%1. Enter the gomuks password again.", banner.account.connectionError)
              : i18n("The gomuks password is needed to connect.")
        actions: Kirigami.Action {
            text: i18nc("@action:button", "Enter Password…")
            icon.name: "lock"
            onTriggered: passwordDialog.open()
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        position: Kirigami.InlineMessage.Position.Header
        visible: !banner.account.needsPassword && banner.account.connectionState === Account.Retrying
        type: Kirigami.MessageType.Warning
        text: i18n("Can't reach gomuks: %1. Retrying…", banner.account.connectionError)
        actions: Kirigami.Action {
            text: i18nc("@action:button", "Retry Now")
            icon.name: "view-refresh"
            onTriggered: banner.account.reconnectNow()
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        position: Kirigami.InlineMessage.Position.Header
        visible: banner.account.clientStateKnown && banner.account.connectionState !== Account.Retrying
                 && (!banner.account.matrixLoggedIn || !banner.account.verified)
        type: Kirigami.MessageType.Information
        text: !banner.account.matrixLoggedIn
              ? i18n("This gomuks isn't logged in to Matrix yet. Finish setting it up in gomuks web.")
              : i18n("This gomuks session isn't verified yet. Verify it in gomuks web to see your rooms.")
        actions: Kirigami.Action {
            text: i18nc("@action:button", "Open gomuks Web")
            icon.name: "internet-services"
            onTriggered: Qt.openUrlExternally(banner.account.serverUrl)
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        position: Kirigami.InlineMessage.Position.Header
        visible: banner.account.syncStatus === "erroring" || banner.account.syncStatus === "permanently-failed"
        type: Kirigami.MessageType.Warning
        text: i18n("gomuks can't sync with the Matrix server: %1", banner.account.syncError)
    }

    QQC2.ProgressBar {
        Layout.fillWidth: true
        visible: !banner.account.needsPassword && (banner.account.connectionState === Account.Connecting
                 || banner.account.connectionState === Account.Initializing)
        indeterminate: true
    }

    Kirigami.PromptDialog {
        id: passwordDialog
        title: i18nc("@title:dialog", "gomuks Password")
        subtitle: i18n("Password for %1 on %2", banner.account.username, banner.account.serverUrl)
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: AccountManager.updatePassword(banner.account, passwordField.text)
        onOpened: {
            passwordField.text = ""
            passwordField.forceActiveFocus()
        }

        Kirigami.PasswordField {
            id: passwordField
            onAccepted: passwordDialog.accept()
        }
    }

    Connections {
        target: AccountManager
        function onPasswordUpdateFailed(account, message) {
            if (account === banner.account) {
                applicationWindow().showPassiveNotification(message)
            }
        }
    }
}
