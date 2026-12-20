// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/** A person: who they are, and a direct chat or a mention. */
Kirigami.Dialog {
    id: dialog

    required property Account account
    required property string userId
    required property string displayName
    required property url avatar
    /** The room this was opened from, if any (for mentions). */
    property string roomId: ""

    signal mentionRequested(string userId, string displayName)

    title: displayName
    preferredWidth: Kirigami.Units.gridUnit * 22
    standardButtons: Kirigami.Dialog.NoButton
    onClosed: destroy()

    customFooterActions: [
        Kirigami.Action {
            icon.name: "im-user"
            text: i18nc("@action:button", "Send Message")
            visible: dialog.userId !== dialog.account.userId
            onTriggered: {
                busy.running = true
                dialog.account.startDirectChat(dialog.userId, (roomId, error) => {
                    busy.running = false
                    if (error.length > 0) {
                        applicationWindow().showPassiveNotification(i18nc("@info", "Could not start the chat: %1", error))
                        return
                    }
                    dialog.close()
                    AccountManager.requestRoom(dialog.account, roomId)
                })
            }
        },
        Kirigami.Action {
            icon.name: "mail-reply-all"
            text: i18nc("@action:button", "Mention")
            visible: dialog.roomId.length > 0
            onTriggered: {
                dialog.mentionRequested(dialog.userId, dialog.displayName)
                dialog.close()
            }
        },
        Kirigami.Action {
            icon.name: "edit-copy"
            text: i18nc("@action:button", "Copy User ID")
            onTriggered: {
                clipboard.text = dialog.userId
                clipboard.selectAll()
                clipboard.copy()
                applicationWindow().showPassiveNotification(i18nc("@info", "User ID copied"))
            }
        }
    ]

    TextEdit {
        id: clipboard
        visible: false
    }

    RowLayout {
        spacing: Kirigami.Units.largeSpacing
        Components.Avatar {
            Layout.preferredWidth: Kirigami.Units.iconSizes.huge
            Layout.preferredHeight: Kirigami.Units.iconSizes.huge
            name: dialog.displayName
            source: dialog.avatar
        }
        ColumnLayout {
            Layout.fillWidth: true
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 2
                text: dialog.displayName
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: dialog.userId
                textFormat: Text.PlainText
                wrapMode: Text.WrapAnywhere
                opacity: 0.7
            }
        }
        QQC2.BusyIndicator {
            id: busy
            running: false
            visible: running
        }
    }
}
