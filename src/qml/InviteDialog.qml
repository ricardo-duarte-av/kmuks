// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** Asks whom to invite to a room, and invites them. */
Kirigami.PromptDialog {
    id: dialog

    required property RoomSettings roomSettings
    required property string roomName
    property string error: ""

    title: i18nc("@title:dialog", "Invite to %1", roomName)
    standardButtons: Kirigami.Dialog.Cancel
    onOpened: {
        inviteField.text = ""
        error = ""
        inviteField.forceActiveFocus()
    }
    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Invite")
        icon.name: "list-add-user"
        enabled: /^@[^:\s]+:\S+$/.test(inviteField.text.trim())
        onTriggered: dialog.roomSettings.invite(inviteField.text.trim(), error => {
            if (error) {
                dialog.error = error
            } else {
                dialog.close()
                applicationWindow().showPassiveNotification(i18nc("@info", "Invited %1", inviteField.text.trim()))
            }
        })
    }
    ColumnLayout {
        QQC2.TextField {
            id: inviteField
            Layout.fillWidth: true
            placeholderText: i18nc("@info:placeholder", "@name:server")
            Accessible.name: i18nc("@label:textbox", "Matrix ID")
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: dialog.error.length > 0
            text: dialog.error
            color: Kirigami.Theme.negativeTextColor
            wrapMode: Text.Wrap
        }
    }
}
