// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/** A room's details: name, topic, encryption, notifications, and its members. */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string roomId
    required property TimelineModel timeline

    /** Asks the room page to insert a mention of @p userId into the composer. */
    signal mentionRequested(string userId, string displayName)

    title: i18nc("@title", "Room Details")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close Room Details")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        PaneHeader {
            Layout.fillWidth: true
            page: page
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing

            Components.Avatar {
                Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                name: page.timeline.roomName
                source: page.timeline.roomAvatar
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading {
                    Layout.fillWidth: true
                    text: page.timeline.roomName
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: page.timeline.topic.length > 0
                    text: page.timeline.topic
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    opacity: 0.8
                }
                RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: page.timeline.encrypted ? "lock" : "unlock"
                    }
                    QQC2.Label {
                        text: page.timeline.encrypted ? i18nc("@info", "End-to-end encrypted") : i18nc("@info", "Not encrypted")
                        font: Kirigami.Theme.smallFont
                    }
                }
                RowLayout {
                    // Read again when the room changes (topic is one of its properties).
                    readonly property var bridge: page.timeline.topic, page.account.bridgeInfo(page.roomId)
                    visible: !!bridge.network
                    spacing: Kirigami.Units.smallSpacing
                    Image {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: parent.bridge.networkAvatar || ""
                        fillMode: Image.PreserveAspectFit
                    }
                    QQC2.Label {
                        text: parent.bridge.channel ? i18nc("@info network, chat there", "Bridged to %1 (%2)", parent.bridge.network, parent.bridge.channel)
                                                    : i18nc("@info", "Bridged to %1", parent.bridge.network || "")
                        textFormat: Text.PlainText
                        font: Kirigami.Theme.smallFont
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            QQC2.Button {
                icon.name: "configure"
                text: i18nc("@action:button", "Room Settings…")
                onClicked: applicationWindow().mainView.pushSidePanel(roomSettingsComponent, {
                    account: page.account,
                    roomId: page.roomId
                })
            }
            QQC2.Button {
                icon.name: "view-list-details"
                text: i18nc("@action:button", "Preferences…")
                onClicked: applicationWindow().mainView.pushSidePanel(roomPrefsComponent, {
                    account: page.account,
                    roomId: page.roomId,
                    roomName: page.timeline.roomName
                })
            }
            QQC2.Button {
                visible: settings.canInvite
                icon.name: "list-add-user"
                text: i18nc("@action:button", "Invite…")
                onClicked: invitePrompt.open()
            }
            QQC2.Button {
                icon.name: "system-log-out"
                text: i18nc("@action:button", "Leave Room…")
                onClicked: leavePrompt.open()
            }
        }

        RowLayout {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label {
                text: i18nc("@label:listbox", "Notifications:")
            }
            QQC2.ComboBox {
                Layout.fillWidth: true
                textRole: "text"
                valueRole: "value"
                model: [
                    { value: "default", text: i18nc("@item:inlistbox", "Default") },
                    { value: "all", text: i18nc("@item:inlistbox", "All messages") },
                    { value: "mentions", text: i18nc("@item:inlistbox", "Mentions and keywords") },
                    { value: "mute", text: i18nc("@item:inlistbox", "Mute") },
                ]
                currentIndex: Math.max(0, indexOfValue(settings.notificationLevel))
                onActivated: settings.setNotificationLevel(currentValue, error => {
                    if (error) {
                        applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the notifications: %1", error))
                    }
                })
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            QQC2.Label {
                Layout.fillWidth: true
                text: page.roomId
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font: Kirigami.Theme.smallFont
                opacity: 0.7
            }
            QQC2.ToolButton {
                icon.name: "edit-copy"
                text: i18nc("@action:button", "Copy Room ID")
                display: QQC2.AbstractButton.IconOnly
                onClicked: {
                    clipboard.text = page.roomId
                    clipboard.selectAll()
                    clipboard.copy()
                    applicationWindow().showPassiveNotification(i18nc("@info", "Room ID copied"))
                }
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
            }
        }

        Kirigami.Heading {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.topMargin: Kirigami.Units.largeSpacing
            level: 3
            text: members.invitedCount > 0
                  ? i18nc("@title", "Members (%1, %2 invited)", members.joinedCount, members.invitedCount)
                  : i18nc("@title", "Members (%1)", members.joinedCount)
        }
        Kirigami.SearchField {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            onTextChanged: members.filterText = text
        }
    }

    TextEdit {
        id: clipboard
        visible: false
    }

    RoomSettings {
        id: settings
        account: page.account
        roomId: page.roomId
    }

    Kirigami.PromptDialog {
        id: invitePrompt
        property string error: ""
        title: i18nc("@title:dialog", "Invite to %1", page.timeline.roomName)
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
            onTriggered: settings.invite(inviteField.text.trim(), error => {
                if (error) {
                    invitePrompt.error = error
                } else {
                    invitePrompt.close()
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
                visible: invitePrompt.error.length > 0
                text: invitePrompt.error
                color: Kirigami.Theme.negativeTextColor
                wrapMode: Text.Wrap
            }
        }
    }

    Kirigami.PromptDialog {
        id: leavePrompt
        title: i18nc("@title:dialog", "Leave %1?", page.timeline.roomName)
        subtitle: settings.joinRule === "public" ? i18nc("@info", "You can come back later.")
                                                 : i18nc("@info", "To come back you may need to be invited again.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Leave")
            icon.name: "system-log-out"
            onTriggered: {
                leavePrompt.close()
                page.account.leaveRoom(page.roomId, error => {
                    if (error) {
                        applicationWindow().showPassiveNotification(i18nc("@info", "Could not leave: %1", error))
                    }
                })
                applicationWindow().mainView.closeSidePanel()
            }
        }
    }

    ListView {
        currentIndex: -1
        model: MemberListModel {
            id: members
            account: page.account
            roomId: page.roomId
        }
        reuseItems: true
        delegate: QQC2.ItemDelegate {
            id: member
            required property string userId
            required property string displayName
            required property url avatar
            required property string membership
            required property string roleName

            width: ListView.view.width
            Accessible.name: displayName
            Accessible.onPressAction: clicked()
            onClicked: page.openUser(member.userId, member.displayName, member.avatar)

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Components.Avatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    name: member.displayName
                    source: member.avatar
                    opacity: member.membership === "invite" ? 0.6 : 1
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: member.displayName
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: member.userId
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                }
                QQC2.Label {
                    visible: member.roleName.length > 0
                    text: member.roleName
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
            }
        }
    }

    /** Shows a member in this column, on top of the room's details. */
    function openUser(userId, displayName, avatar) {
        const user = applicationWindow().mainView.pushSidePanel(userPage, {
            account: page.account,
            userId: userId,
            displayName: displayName,
            avatar: avatar,
            roomId: page.roomId,
            members: members
        })
        user.mentionRequested.connect(page.mentionRequested)
    }

    Component {
        id: userPage
        UserPage {}
    }

    Component {
        id: roomPrefsComponent
        RoomPreferencesPage {}
    }

    Component {
        id: roomSettingsComponent
        RoomSettingsPage {}
    }
}
