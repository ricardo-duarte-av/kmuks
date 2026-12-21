// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Picking the room something goes to: files or text shared to kmuks from elsewhere (the room
 * opens with them ready to send), or a message forwarded (sent as soon as the room is picked).
 * With several accounts, chips choose which one it goes as.
 */
Kirigami.Dialog {
    id: dialog

    /** Shared from elsewhere: local files, and text. */
    property var files: []
    property string text: ""
    /** Forwarding: the message, and the account and room it is in. */
    property Account forwardAccount: null
    property string forwardRoomId: ""
    property string forwardEventId: ""
    property string forwardPreview: ""
    readonly property bool forwarding: forwardEventId.length > 0

    /** The account it goes as. */
    property Account account: AccountManager.activeAccount
    property var targets: []
    /** Forwarding sends something: the room picked waits for the Forward button. */
    property string chosenRoomId: ""
    property string chosenRoomName: ""

    /** The room was picked: forward, or hand the share to the window. */
    signal shareTo(Account account, string roomId, var files, string text)

    function reloadTargets() {
        dialog.targets = dialog.account ? dialog.account.shareTargets() : []
    }

    title: forwarding ? i18nc("@title:dialog", "Forward Message") : i18nc("@title:dialog", "Share")
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Cancel
    padding: 0

    customFooterActions: [
        Kirigami.Action {
            visible: dialog.forwarding
            enabled: dialog.chosenRoomId.length > 0
            icon.name: "mail-forward"
            text: dialog.chosenRoomId.length > 0 ? i18nc("@action:button", "Forward to %1", dialog.chosenRoomName) : i18nc("@action:button", "Forward")
            onTriggered: {
                dialog.shareTo(dialog.account, dialog.chosenRoomId, [], "")
                dialog.close()
            }
        }
    ]

    onAccountChanged: {
        dialog.chosenRoomId = ""
        reloadTargets()
    }
    onOpened: {
        dialog.chosenRoomId = ""
        reloadTargets()
        search.text = ""
        search.forceActiveFocus()
    }

    ColumnLayout {
        spacing: 0

        // What is being shared.
        QQC2.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            textFormat: Text.PlainText
            opacity: 0.8
            text: {
                if (dialog.forwarding) {
                    return dialog.forwardPreview
                }
                const parts = []
                if (dialog.files.length === 1) {
                    parts.push(decodeURIComponent(dialog.files[0].toString().split("/").pop()))
                } else if (dialog.files.length > 1) {
                    parts.push(i18ncp("@info", "%1 file", "%1 files", dialog.files.length))
                }
                if (dialog.text.length > 0) {
                    parts.push(dialog.text)
                }
                return parts.join("\n")
            }
        }

        // Which account it goes as.
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            visible: AccountManager.count > 1
            Repeater {
                model: AccountManager
                delegate: QQC2.Button {
                    id: chip
                    required property var account
                    checkable: true
                    checked: account === dialog.account
                    text: account.displayName || account.username
                    icon.source: account.avatarMxc.length > 0 ? account.mediaImageUrl(account.avatarMxc) : ""
                    icon.color: "transparent"
                    Accessible.name: i18nc("@action:button", "As %1", text)
                    onClicked: {
                        dialog.account = account
                        checked = Qt.binding(() => chip.account === dialog.account)
                    }
                    QQC2.ToolTip.text: account.userId
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }

        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            placeholderText: i18nc("@info:placeholder", "Search rooms…")
            Keys.onDownPressed: {
                rooms.forceActiveFocus()
                rooms.currentIndex = 0
            }
            onAccepted: {
                if (rooms.count > 0) {
                    rooms.itemAtIndex(0).pick()
                }
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            // A fixed height: the dialog doesn't change size (and move what is under the pointer)
            // as the search narrows the list.
            Layout.preferredHeight: Kirigami.Units.gridUnit * 18
            ListView {
                id: rooms
                clip: true
                keyNavigationEnabled: true
                model: {
                    const words = search.text.toLowerCase().split(/\s+/).filter(w => w.length > 0)
                    return dialog.targets.filter(t => words.every(w => t.name.toLowerCase().includes(w)))
                }
                delegate: QQC2.ItemDelegate {
                    id: room
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    highlighted: dialog.forwarding ? room.modelData.roomId === dialog.chosenRoomId : ListView.isCurrentItem
                    text: modelData.name
                    Accessible.name: text
                    function pick() {
                        if (dialog.forwarding) {
                            // Chosen only: sending takes the Forward button.
                            dialog.chosenRoomId = room.modelData.roomId
                            dialog.chosenRoomName = room.modelData.name
                            return
                        }
                        dialog.shareTo(dialog.account, room.modelData.roomId, dialog.files, dialog.text)
                        dialog.close()
                    }
                    onClicked: pick()
                    Keys.onReturnPressed: pick()
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        RoundAvatar {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                            name: room.modelData.name
                            source: room.modelData.avatar
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: room.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                    }
                }
                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 4
                    visible: rooms.count === 0
                    text: search.text.length > 0 ? i18nc("@info", "No rooms match") : i18nc("@info", "No rooms to share to")
                }
            }
        }
    }
}
