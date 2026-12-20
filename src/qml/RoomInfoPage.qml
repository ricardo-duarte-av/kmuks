// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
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

    // The side panel column (room details now; threads, members, widgets and calls later):
    // resizable, with its width remembered.
    Kirigami.ColumnView.fillWidth: false
    Kirigami.ColumnView.interactiveResizeEnabled: true
    Kirigami.ColumnView.minimumWidth: Kirigami.Units.gridUnit * 14
    Kirigami.ColumnView.maximumWidth: Kirigami.Units.gridUnit * 45
    Kirigami.ColumnView.preferredWidth: panelSettings.sidePanelWidth
    Kirigami.ColumnView.onInteractiveResizingChanged: {
        if (!Kirigami.ColumnView.interactiveResizing) {
            panelSettings.sidePanelWidth = Kirigami.ColumnView.preferredWidth
        }
    }

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close Room Details")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().pageStack.pop()
        }
    ]

    Settings {
        id: panelSettings
        category: "Layout"
        property real sidePanelWidth: Kirigami.Units.gridUnit * 20
    }

    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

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
            }
        }

        QQC2.Switch {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            text: i18nc("@option:check", "Mute notifications")
            checked: page.account.isMuted(page.roomId)
            onToggled: page.account.setMuted(page.roomId, checked)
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
            onClicked: userDialog.createObject(page, {
                account: page.account,
                userId: member.userId,
                displayName: member.displayName,
                avatar: member.avatar,
                roomId: page.roomId
            }).open()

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

    Component {
        id: userDialog
        UserDialog {
            onMentionRequested: (userId, displayName) => page.mentionRequested(userId, displayName)
        }
    }
}
