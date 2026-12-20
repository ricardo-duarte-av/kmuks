// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

Kirigami.ScrollablePage {
    id: page

    required property Account account

    title: i18nc("@title", "Rooms")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Spaces")
            icon.name: "view-group"
            checkable: true
            checked: roomsProxy.showSpaces
            onToggled: roomsProxy.showSpaces = checked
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

            width: ListView.view.width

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
                return roomsProxy.showSpaces ? i18n("No spaces") : i18n("No rooms yet")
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
}
