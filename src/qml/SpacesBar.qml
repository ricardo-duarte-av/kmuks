// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/**
 * The leftmost column: the account on top, then the sections (everything, direct chats, each
 * top-level space). Collapsed it shows icons only; expanded, their names too.
 */
QQC2.Control {
    id: bar

    required property Account account
    /** The room list's filter, whose section this picks. */
    required property RoomListProxy proxy
    required property bool expanded
    signal toggleExpanded()
    signal accountMenuRequested(Item source)

    padding: 0
    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false
    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
    }

    contentItem: ColumnLayout {
        spacing: 0

        // The account, level with the other columns' title bars.
        QQC2.ToolBar {
            Layout.fillWidth: true
            implicitHeight: Kirigami.Units.gridUnit * 2 + Kirigami.Units.smallSpacing * 2
            position: QQC2.ToolBar.Header
            padding: 0
            contentItem: QQC2.ItemDelegate {
                id: accountButton
                padding: Kirigami.Units.smallSpacing
                text: bar.account.displayName || bar.account.username
                Accessible.name: i18nc("@action:button", "Account: %1", text)
                onClicked: bar.accountMenuRequested(accountButton)
                QQC2.ToolTip.text: bar.account.userId
                QQC2.ToolTip.visible: hovered && !bar.expanded
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 3 - 2 * Kirigami.Units.smallSpacing
                        Layout.fillHeight: true
                        Components.Avatar {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.medium
                            height: width
                            name: accountButton.text
                            source: bar.account.avatarMxc.length > 0 ? bar.account.mediaImageUrl(bar.account.avatarMxc) : ""
                        }
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: bar.expanded
                        text: accountButton.text
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.bold: true
                    }
                }
            }
        }

        ListView {
            id: sections
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Delegates scrolled past the ends must not draw over the account or the toggle.
            clip: true
            model: bar.account.spaces
            spacing: Kirigami.Units.smallSpacing
            topMargin: Kirigami.Units.smallSpacing
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                policy: QQC2.ScrollBar.AsNeeded
                visible: bar.expanded && sections.contentHeight > sections.height
            }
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
                highlighted: bar.proxy.section === section
                onClicked: bar.proxy.section = section
                Accessible.name: displayName
                Accessible.onPressAction: clicked()
                QQC2.ToolTip.text: displayName
                QQC2.ToolTip.visible: hovered && !bar.expanded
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
                        visible: bar.expanded
                        text: sectionDelegate.displayName
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.bold: sectionDelegate.unreadRooms > 0
                    }
                }
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }
        QQC2.ToolButton {
            Layout.fillWidth: true
            icon.name: bar.expanded ? "sidebar-collapse-left" : "sidebar-expand-left"
            text: bar.expanded ? i18nc("@action:button", "Hide Space Names") : i18nc("@action:button", "Show Space Names")
            display: QQC2.AbstractButton.IconOnly
            onClicked: bar.toggleExpanded()
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
