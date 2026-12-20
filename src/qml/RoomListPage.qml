// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

Kirigami.Page {
    id: page

    required property Account account
    /** The room open next to the list. */
    property string currentRoomId: ""

    title: i18nc("@title", "Rooms")
    Kirigami.ColumnView.fillWidth: false
    implicitWidth: Kirigami.Units.gridUnit * 23
    padding: 0

    function openRoom(roomId) {
        const stack = applicationWindow().pageStack
        while (stack.depth > 1) {
            stack.pop()
        }
        page.currentRoomId = roomId
        stack.push(roomComponent, { account: page.account, roomId: roomId })
    }

    /** Opens a room, or the invitation dialog for an invited room. */
    function showRoom(roomId) {
        if (page.account.isInvite(roomId)) {
            const rooms = page.account.rooms
            inviteDialog.roomId = roomId
            inviteDialog.roomName = ""
            inviteDialog.inviter = ""
            for (let i = 0; i < rooms.rowCount(); ++i) {
                const idx = rooms.index(i, 0)
                if (rooms.data(idx, RoomListModel.RoomIdRole) === roomId) {
                    inviteDialog.roomName = rooms.data(idx, RoomListModel.DisplayNameRole)
                    inviteDialog.inviter = rooms.data(idx, RoomListModel.PreviewRole)
                }
            }
            inviteDialog.open()
        } else {
            page.openRoom(roomId)
        }
    }

    Component {
        id: roomComponent
        RoomPage {}
    }

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Switch Account…")
            icon.name: "system-users"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            visible: AccountManager.count > 1
            onTriggered: accountsDialog.open()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Add Account…")
            icon.name: "list-add-user"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: applicationWindow().showLogin()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Remove This Account")
            icon.name: "list-remove-user"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: removeDialog.open()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "About kmuks")
            icon.name: "help-about"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: applicationWindow().showAbout()
        }
    ]

    header: ColumnLayout {
        spacing: 0
        ConnectionBanner {
            Layout.fillWidth: true
            account: page.account
        }
        Kirigami.SearchField {
            id: searchField
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            onTextChanged: roomsProxy.filterText = text
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Sections: everything, direct chats, each top-level space.
        QQC2.ScrollView {
            Layout.fillHeight: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff
            QQC2.ScrollBar.vertical.policy: QQC2.ScrollBar.AlwaysOff

            ListView {
                id: sections
                model: page.account.spaces
                spacing: Kirigami.Units.smallSpacing
                topMargin: Kirigami.Units.smallSpacing
                delegate: QQC2.ItemDelegate {
                    id: sectionDelegate
                    required property string section
                    required property string displayName
                    required property url avatar
                    required property string iconName
                    required property int unreadRooms
                    required property int notifyingRooms
                    required property int highlightRooms

                    width: ListView.view.width
                    height: width
                    padding: Kirigami.Units.smallSpacing
                    highlighted: roomsProxy.section === section
                    onClicked: roomsProxy.section = section
                    Accessible.name: displayName
                    Accessible.onPressAction: clicked()
                    QQC2.ToolTip.text: displayName
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.medium
                            height: width
                            visible: sectionDelegate.iconName.length > 0
                            source: sectionDelegate.iconName
                        }
                        Components.Avatar {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.medium
                            height: width
                            visible: sectionDelegate.iconName.length === 0
                            name: sectionDelegate.displayName
                            source: sectionDelegate.avatar
                        }
                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            visible: sectionDelegate.notifyingRooms > 0 || sectionDelegate.unreadRooms > 0
                            width: sectionDelegate.notifyingRooms > 0 ? Kirigami.Units.gridUnit * 0.6 : Kirigami.Units.gridUnit * 0.4
                            height: width
                            radius: width / 2
                            color: sectionDelegate.highlightRooms > 0 ? Kirigami.Theme.negativeTextColor
                                 : sectionDelegate.notifyingRooms > 0 ? Kirigami.Theme.highlightColor
                                 : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff
            Kirigami.Theme.colorSet: Kirigami.Theme.View
            Kirigami.Theme.inherit: false
            background: Rectangle {
                color: Kirigami.Theme.backgroundColor
            }

            ListView {
                id: list

                model: RoomListProxy {
                    id: roomsProxy
                    sourceModel: page.account.rooms
                }

                reuseItems: true

                delegate: QQC2.ItemDelegate {
                    id: delegate

                    required property string roomId
                    required property string displayName
                    required property url avatar
                    required property string preview
                    required property string previewSender
                    required property int unreadMessages
                    required property int unreadNotifications
                    required property int unreadHighlights
                    required property bool markedUnread
                    required property bool isInvite
                    required property string inviter

                    width: ListView.view.width
                    highlighted: roomId === page.currentRoomId
                    Accessible.name: displayName
                    Accessible.onPressAction: clicked()
                    onClicked: {
                        if (isInvite) {
                            inviteDialog.roomId = roomId
                            inviteDialog.roomName = displayName
                            inviteDialog.inviter = preview
                            inviteDialog.open()
                        } else {
                            page.openRoom(roomId)
                        }
                    }

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing

                        Components.Avatar {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                            name: delegate.displayName
                            source: delegate.avatar
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0

                            QQC2.Label {
                                Layout.fillWidth: true
                                text: delegate.displayName
                                elide: Text.ElideRight
                                font.bold: delegate.unreadMessages > 0 || delegate.markedUnread || delegate.isInvite
                                textFormat: Text.PlainText
                            }

                            QQC2.Label {
                                Layout.fillWidth: true
                                text: delegate.isInvite ? i18n("Invited by %1", delegate.preview)
                                                        : (delegate.previewSender.length > 0 ? delegate.previewSender + ": " : "") + delegate.preview
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                textFormat: Text.PlainText
                                opacity: 0.7
                                font: Kirigami.Theme.smallFont
                            }
                        }

                        QQC2.Label {
                            readonly property int count: delegate.unreadNotifications > 0 ? delegate.unreadNotifications : 0
                            visible: count > 0 || delegate.markedUnread
                            text: count > 0 ? count : ""
                            color: Kirigami.Theme.highlightedTextColor
                            horizontalAlignment: Text.AlignHCenter
                            leftPadding: Kirigami.Units.smallSpacing
                            rightPadding: Kirigami.Units.smallSpacing
                            Layout.minimumWidth: Kirigami.Units.gridUnit
                            background: Rectangle {
                                radius: height / 2
                                color: delegate.unreadHighlights > 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.highlightColor
                            }
                        }
                    }
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 4
                    visible: list.count === 0
                    icon.name: searchField.text.length > 0 ? "search" : "im-user"
                    text: {
                        if (searchField.text.length > 0) {
                            return i18n("No rooms match")
                        }
                        if (!page.account.initialSyncDone) {
                            return page.account.initialSyncRooms > 0 ? i18n("Loading rooms… (%1)", page.account.initialSyncRooms) : i18n("Connecting to gomuks…")
                        }
                        return roomsProxy.section === "home" ? i18n("No rooms yet")
                     : roomsProxy.section === "dms" ? i18n("No direct messages")
                     : i18n("No rooms in this space")
                    }
                }
            }

        }
    }

    Kirigami.Dialog {
        id: accountsDialog
        title: i18nc("@title:dialog", "Switch Account")
        standardButtons: Kirigami.Dialog.Close
        preferredWidth: Kirigami.Units.gridUnit * 20

        ListView {
            implicitHeight: contentHeight
            model: AccountManager
            delegate: QQC2.ItemDelegate {
                required property var account
                width: ListView.view.width
                text: account.displayName || account.username
                icon.name: account === AccountManager.activeAccount ? "checkmark" : ""
                onClicked: {
                    AccountManager.setActiveAccount(account)
                    accountsDialog.close()
                }
            }
        }
    }

    Kirigami.PromptDialog {
        id: removeDialog
        title: i18nc("@title:dialog", "Remove Account")
        subtitle: i18n("Forget %1 on this computer? gomuks itself stays logged in to Matrix.", page.account.displayName || page.account.username)
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: AccountManager.removeAccount(page.account)
    }

    Kirigami.PromptDialog {
        id: inviteDialog
        property string roomId
        property string roomName
        property string inviter
        property string error
        title: roomName
        subtitle: error.length > 0 ? error : i18n("%1 invited you to this room.", inviter)
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: i18nc("@action:button", "Join")
                icon.name: "dialog-ok"
                onTriggered: {
                    const roomId = inviteDialog.roomId
                    page.account.acceptInvite(roomId, error => {
                        if (error.length > 0) {
                            inviteDialog.error = i18n("Could not join: %1", error)
                        } else {
                            inviteDialog.close()
                            page.openRoom(roomId)
                        }
                    })
                }
            },
            Kirigami.Action {
                text: i18nc("@action:button", "Decline")
                icon.name: "dialog-cancel"
                onTriggered: page.account.declineInvite(inviteDialog.roomId, error => {
                    if (error.length > 0) {
                        inviteDialog.error = i18n("Could not decline: %1", error)
                    } else {
                        inviteDialog.close()
                    }
                })
            }
        ]
        onClosed: error = ""
    }

    Kirigami.PromptDialog {
        id: leaveDialog
        property string roomId
        property string roomName
        title: i18nc("@title:dialog", "Leave Room")
        subtitle: i18n("Leave %1? You will need an invitation to come back if the room is private.", roomName)
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: {
            const roomId = leaveDialog.roomId
            page.account.leaveRoom(roomId, error => {
                if (error.length > 0) {
                    applicationWindow().showPassiveNotification(i18n("Could not leave the room: %1", error))
                } else if (page.currentRoomId === roomId) {
                    const stack = applicationWindow().pageStack
                    while (stack.depth > 1) {
                        stack.pop()
                    }
                    page.currentRoomId = ""
                }
            })
        }
    }
}
