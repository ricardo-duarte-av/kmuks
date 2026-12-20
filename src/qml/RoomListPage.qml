// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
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
    // A resizable column; its width is remembered.
    Kirigami.ColumnView.fillWidth: false
    Kirigami.ColumnView.interactiveResizeEnabled: true
    Kirigami.ColumnView.minimumWidth: Kirigami.Units.gridUnit * 12
    Kirigami.ColumnView.maximumWidth: Kirigami.Units.gridUnit * 40
    Kirigami.ColumnView.preferredWidth: columnSettings.roomListWidth
    Kirigami.ColumnView.onInteractiveResizingChanged: {
        if (!Kirigami.ColumnView.interactiveResizing) {
            columnSettings.roomListWidth = Kirigami.ColumnView.preferredWidth
        }
    }

    Settings {
        id: columnSettings
        category: "Layout"
        property real roomListWidth: Kirigami.Units.gridUnit * 23
        property bool spacesExpanded: false
    }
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
            text: i18nc("@action:button", "New Direct Message…")
            icon.name: "im-user"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: newChatDialog.open()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "New Room…")
            icon.name: "list-add"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: createRoomDialog.open()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Join Room…")
            icon.name: "irc-join-channel"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: joinRoomDialog.open()
        },
        Kirigami.Action {
            separator: true
            displayHint: Kirigami.DisplayHint.AlwaysHide
        },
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

        // Sections: everything, direct chats, each top-level space. Collapsed it shows icons only;
        // expanded (remembered), their names too.
        ColumnLayout {
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.preferredWidth: columnSettings.spacesExpanded ? Kirigami.Units.gridUnit * 11 : Kirigami.Units.gridUnit * 3
            spacing: 0

            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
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
                        height: Kirigami.Units.gridUnit * 3
                        padding: Kirigami.Units.smallSpacing
                        highlighted: roomsProxy.section === section
                        onClicked: roomsProxy.section = section
                        Accessible.name: displayName
                        Accessible.onPressAction: clicked()
                        QQC2.ToolTip.text: displayName
                        QQC2.ToolTip.visible: hovered && !columnSettings.spacesExpanded
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Item {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 3 - 2 * Kirigami.Units.smallSpacing
                                Layout.fillHeight: true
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
                            QQC2.Label {
                                Layout.fillWidth: true
                                visible: columnSettings.spacesExpanded
                                text: sectionDelegate.displayName
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.bold: sectionDelegate.unreadRooms > 0
                            }
                        }
                    }
                }
            }

            QQC2.ToolButton {
                Layout.fillWidth: true
                icon.name: columnSettings.spacesExpanded ? "sidebar-collapse-left" : "sidebar-expand-left"
                text: columnSettings.spacesExpanded ? i18nc("@action:button", "Hide Space Names") : i18nc("@action:button", "Show Space Names")
                display: QQC2.AbstractButton.IconOnly
                onClicked: columnSettings.spacesExpanded = !columnSettings.spacesExpanded
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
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

    // Opens the room once it exists, or says what went wrong.
    function openWhenReady(dialog) {
        return (roomId, error) => {
            dialog.busy = false
            if (error.length > 0) {
                dialog.error = error
                return
            }
            dialog.close()
            page.openRoom(roomId)
        }
    }

    Kirigami.PromptDialog {
        id: newChatDialog
        property bool busy: false
        property string error: ""
        title: i18nc("@title:dialog", "New Direct Message")
        subtitle: error.length > 0 ? error : i18n("The Matrix ID of the person, like @someone:example.org.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onOpened: { userField.text = ""; error = ""; userField.forceActiveFocus() }
        onAccepted: {
            busy = true
            page.account.startDirectChat(userField.text.trim(), page.openWhenReady(newChatDialog))
        }
        QQC2.TextField {
            id: userField
            placeholderText: "@someone:example.org"
            enabled: !newChatDialog.busy
            Accessible.name: i18nc("@label", "Matrix ID")
            onAccepted: newChatDialog.accept()
        }
    }

    Kirigami.PromptDialog {
        id: joinRoomDialog
        property bool busy: false
        property string error: ""
        title: i18nc("@title:dialog", "Join Room")
        subtitle: error.length > 0 ? error : i18n("A room address like #room:example.org, a room ID, or a matrix.to link.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onOpened: { roomField.text = ""; error = ""; roomField.forceActiveFocus() }
        onAccepted: {
            busy = true
            page.account.joinRoom(roomField.text.trim(), page.openWhenReady(joinRoomDialog))
        }
        QQC2.TextField {
            id: roomField
            placeholderText: "#room:example.org"
            enabled: !joinRoomDialog.busy
            Accessible.name: i18nc("@label", "Room address")
            onAccepted: joinRoomDialog.accept()
        }
    }

    Kirigami.Dialog {
        id: createRoomDialog
        property bool busy: false
        property string error: ""
        title: i18nc("@title:dialog", "New Room")
        preferredWidth: Kirigami.Units.gridUnit * 24
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "list-add"
                text: i18nc("@action:button", "Create")
                enabled: roomNameField.text.trim().length > 0 && !createRoomDialog.busy
                onTriggered: {
                    createRoomDialog.busy = true
                    page.account.createRoom(roomNameField.text.trim(), roomTopicField.text.trim(), publicSwitch.checked,
                                            encryptedSwitch.checked, page.openWhenReady(createRoomDialog))
                }
            }
        ]
        onOpened: {
            roomNameField.text = ""
            roomTopicField.text = ""
            publicSwitch.checked = false
            encryptedSwitch.checked = true
            error = ""
            busy = false
            roomNameField.forceActiveFocus()
        }
        ColumnLayout {
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                visible: createRoomDialog.error.length > 0
                text: createRoomDialog.error
            }
            QQC2.TextField {
                id: roomNameField
                Layout.fillWidth: true
                placeholderText: i18nc("@info:placeholder", "Name")
                Accessible.name: i18nc("@label", "Room name")
            }
            QQC2.TextField {
                id: roomTopicField
                Layout.fillWidth: true
                placeholderText: i18nc("@info:placeholder", "Topic (optional)")
                Accessible.name: i18nc("@label", "Room topic")
            }
            QQC2.Switch {
                id: publicSwitch
                text: i18nc("@option:check", "Public (anyone can find and join it)")
                onToggled: if (checked) encryptedSwitch.checked = false
            }
            QQC2.Switch {
                id: encryptedSwitch
                text: i18nc("@option:check", "End-to-end encrypted")
            }
        }
    }
}
