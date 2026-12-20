// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** Asks before leaving a room. */
Kirigami.PromptDialog {
    id: dialog

    required property Account account
    required property RoomSettings roomSettings
    required property string roomId
    required property string roomName

    title: i18nc("@title:dialog", "Leave %1?", roomName)
    subtitle: roomSettings.joinRule === "public" ? i18nc("@info", "You can come back later.")
                                             : i18nc("@info", "To come back you may need to be invited again.")
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Leave")
        icon.name: "system-log-out"
        onTriggered: {
            dialog.close()
            dialog.account.leaveRoom(dialog.roomId, error => {
                if (error) {
                    applicationWindow().showPassiveNotification(i18nc("@info", "Could not leave: %1", error))
                }
            })
            applicationWindow().mainView.closeSidePanel()
        }
    }
}
