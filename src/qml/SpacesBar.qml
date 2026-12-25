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
    signal manageSpaceRequested(string spaceId)
    signal spaceSettingsRequested(string spaceId)

    // Each by itself: the desktop style sets them one by one.
    topPadding: 0
    leftPadding: 0
    rightPadding: 0
    bottomPadding: 0
    // Straight on the window's backdrop, unlike the other columns.
    background: null

    contentItem: ColumnLayout {
        spacing: 0

        // The account, level with the other columns' title bars.
        Item {
            Layout.fillWidth: true
            implicitHeight: Style.headerHeight
            QQC2.ItemDelegate {
                id: accountButton
                anchors.fill: parent
                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                topPadding: Kirigami.Units.smallSpacing
                bottomPadding: Kirigami.Units.smallSpacing
                leftInset: Style.rowInset
                rightInset: Style.rowInset
                topInset: 0
                bottomInset: 0
                background: RowBackground {
                    control: accountButton
                }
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
                        RoundAvatar {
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
                    // The account menu (also on a click anywhere here).
                    QQC2.ToolButton {
                        id: accountMenuButton
                        visible: bar.expanded
                        icon.name: "overflow-menu"
                        text: i18nc("@action:button", "Account Menu")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: bar.accountMenuRequested(accountButton)
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }
            }
        }

        // The other accounts: one click switches to them.
        Repeater {
            model: AccountManager
            delegate: QQC2.ItemDelegate {
                id: otherAccount
                required property var account
                Layout.fillWidth: true
                visible: account !== bar.account
                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                topPadding: Kirigami.Units.smallSpacing
                bottomPadding: Kirigami.Units.smallSpacing
                leftInset: Style.rowInset
                rightInset: Style.rowInset
                topInset: 0
                bottomInset: 0
                background: RowBackground {
                    control: otherAccount
                }
                text: account.displayName || account.username
                Accessible.name: i18nc("@action:button", "Switch to %1", text)
                onClicked: AccountManager.setActiveAccount(account)
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Switch to %1", account.userId)
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 3 - 2 * Kirigami.Units.smallSpacing
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        RoundAvatar {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.smallMedium
                            height: width
                            name: otherAccount.text
                            source: otherAccount.account.avatarMxc.length > 0 ? otherAccount.account.mediaImageUrl(otherAccount.account.avatarMxc) : ""
                        }
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: bar.expanded
                        text: otherAccount.text
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        opacity: 0.8
                    }
                }
            }
        }
        // With several accounts, adding another is at hand too (and in the account menu).
        QQC2.ItemDelegate {
            id: addAccount
            Layout.fillWidth: true
            visible: AccountManager.count > 1
            leftPadding: Kirigami.Units.smallSpacing
            rightPadding: Kirigami.Units.smallSpacing
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.smallSpacing
            leftInset: Style.rowInset
            rightInset: Style.rowInset
            topInset: 0
            bottomInset: 0
            background: RowBackground {
                control: addAccount
            }
            text: i18nc("@action:button", "Add Account…")
            onClicked: applicationWindow().showLogin()
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered && !bar.expanded
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Item {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3 - 2 * Kirigami.Units.smallSpacing
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        source: "list-add-user"
                    }
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: bar.expanded
                    text: addAccount.text
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    opacity: 0.8
                }
            }
        }
        Item {
            Layout.preferredHeight: Kirigami.Units.largeSpacing
            visible: AccountManager.count > 1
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
            QQC2.ScrollBar.vertical: SlimScrollBar {
                id: sectionsScroll
                policy: QQC2.ScrollBar.AsNeeded
                visible: bar.expanded && sections.contentHeight > sections.height
            }
            delegate: QQC2.ItemDelegate {
                id: sectionDelegate
                required property int index
                required property string section
                required property string displayName
                required property url avatar
                required property string iconName
                required property int unreadRooms
                required property int notifyingRooms
                required property int highlightRooms
                required property int depth
                required property bool hasSubspaces
                required property bool expanded
                readonly property bool isSpace: section !== "home" && section !== "dms"
                readonly property bool topLevel: isSpace && depth === 0

                // Clear of the scroll bar, which would cover the subspaces' arrow.
                width: ListView.view.width - (sectionsScroll.visible ? sectionsScroll.width : 0)
                height: depth > 0 ? Kirigami.Units.gridUnit * 2.5 : Kirigami.Units.gridUnit * 3
                topPadding: Kirigami.Units.smallSpacing
                bottomPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                leftInset: Style.rowInset
                rightInset: Style.rowInset
                topInset: 0
                bottomInset: 0
                readonly property bool current: bar.proxy.section === section
                background: RowBackground {
                    control: sectionDelegate
                    selected: sectionDelegate.current
                    // The section in use, marked at the window's edge.
                    Rectangle {
                        x: -Style.rowInset - width / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: 6
                        height: sectionDelegate.current ? Math.round(parent.height / 2) : 0
                        radius: width / 2
                        color: Kirigami.Theme.highlightColor
                        Behavior on height {
                            NumberAnimation {
                                duration: Kirigami.Units.shortDuration
                                easing.type: Easing.OutCubic
                            }
                        }
                    }
                }
                Accessible.selected: current
                leftPadding: Kirigami.Units.smallSpacing + (bar.expanded ? depth * Kirigami.Units.gridUnit : depth * Kirigami.Units.smallSpacing)
                onClicked: bar.proxy.section = section
                Accessible.name: displayName
                Accessible.onPressAction: clicked()
                QQC2.ToolTip.text: displayName
                QQC2.ToolTip.visible: hovered && !bar.expanded
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    enabled: sectionDelegate.isSpace
                    onTapped: spaceMenu.openFor(sectionDelegate)
                }
                Keys.onMenuPressed: if (isSpace) spaceMenu.openFor(sectionDelegate)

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
                        RoundAvatar {
                            anchors.centerIn: parent
                            // Scaled like other avatars, within the bar.
                            width: Math.min(parent.width, Math.round((sectionDelegate.depth > 0 ? Kirigami.Units.iconSizes.smallMedium : Kirigami.Units.iconSizes.medium)
                                                                     * AppSettings.avatarScale / 100))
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
                        // Collapsed: the subspaces' arrow sits on the avatar's lower corner.
                        QQC2.ToolButton {
                            visible: sectionDelegate.hasSubspaces && !bar.expanded
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            width: Kirigami.Units.iconSizes.small + 4
                            height: width
                            padding: 0
                            icon.name: sectionDelegate.expanded ? "arrow-down" : "arrow-right"
                            icon.width: Kirigami.Units.iconSizes.small
                            icon.height: Kirigami.Units.iconSizes.small
                            text: sectionDelegate.expanded ? i18nc("@action:button", "Hide Subspaces") : i18nc("@action:button", "Show Subspaces")
                            display: QQC2.AbstractButton.IconOnly
                            onClicked: bar.account.spaces.toggleExpanded(sectionDelegate.section)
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
                    QQC2.ToolButton {
                        visible: sectionDelegate.hasSubspaces && bar.expanded
                        icon.name: sectionDelegate.expanded ? "arrow-down" : "arrow-right"
                        text: sectionDelegate.expanded ? i18nc("@action:button", "Hide Subspaces") : i18nc("@action:button", "Show Subspaces")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: bar.account.spaces.toggleExpanded(sectionDelegate.section)
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }
            }
        }

        QQC2.Menu {
            id: spaceMenu
            property string section: ""
            property string name: ""
            property bool topLevel: false
            property int row: -1

            function openFor(item) {
                section = item.section
                name = item.displayName
                topLevel = item.topLevel
                row = item.index
                popup(item)
            }

            QQC2.MenuItem {
                visible: spaceMenu.topLevel
                height: visible ? implicitHeight : 0
                icon.name: "go-up"
                text: i18nc("@action:inmenu", "Move Up")
                enabled: bar.account.spaces.topLevelIndex(spaceMenu.row) > 0
                onTriggered: bar.account.spaces.moveSpace(spaceMenu.section, bar.account.spaces.topLevelIndex(spaceMenu.row) - 1)
            }
            QQC2.MenuItem {
                visible: spaceMenu.topLevel
                height: visible ? implicitHeight : 0
                icon.name: "go-down"
                text: i18nc("@action:inmenu", "Move Down")
                onTriggered: bar.account.spaces.moveSpace(spaceMenu.section, bar.account.spaces.topLevelIndex(spaceMenu.row) + 1)
            }
            QQC2.MenuItem {
                icon.name: "view-sort"
                text: i18nc("@action:inmenu", "Order Spaces…")
                onTriggered: orderDialog.open()
            }
            QQC2.MenuItem {
                icon.name: "expand"
                text: i18nc("@action:inmenu", "Expand All Subspaces")
                onTriggered: bar.account.spaces.setAllExpanded(true)
            }
            QQC2.MenuItem {
                icon.name: "collapse"
                text: i18nc("@action:inmenu", "Collapse All Subspaces")
                onTriggered: bar.account.spaces.setAllExpanded(false)
            }
            QQC2.MenuSeparator {}
            QQC2.MenuItem {
                icon.name: "view-list-tree"
                text: i18nc("@action:inmenu", "Manage Rooms…")
                onTriggered: bar.manageSpaceRequested(spaceMenu.section)
            }
            QQC2.MenuItem {
                icon.name: "configure"
                text: i18nc("@action:inmenu", "Space Settings…")
                onTriggered: bar.spaceSettingsRequested(spaceMenu.section)
            }
            QQC2.MenuItem {
                icon.name: "system-log-out"
                text: i18nc("@action:inmenu", "Leave Space…")
                onTriggered: leavePrompt.open()
            }
        }

        OrderSpacesDialog {
            id: orderDialog
            spaces: bar.account.spaces
        }

        Kirigami.PromptDialog {
            id: leavePrompt
            title: i18nc("@title:dialog", "Leave %1?", spaceMenu.name)
            subtitle: i18nc("@info", "Its rooms stay joined: leave them one by one if you want to.")
            standardButtons: Kirigami.Dialog.Cancel
            customFooterActions: Kirigami.Action {
                text: i18nc("@action:button", "Leave")
                icon.name: "system-log-out"
                onTriggered: {
                    const section = spaceMenu.section
                    leavePrompt.close()
                    if (bar.proxy.section === section) {
                        bar.proxy.section = "home"
                    }
                    bar.account.leaveRoom(section, error => {
                        if (error) {
                            applicationWindow().showPassiveNotification(i18nc("@info", "Could not leave: %1", error))
                        }
                    })
                }
            }
        }

        // Expand or collapse every space's subspaces.
        RowLayout {
            Layout.fillWidth: true
            visible: bar.expanded
            spacing: 0
            QQC2.ToolButton {
                Layout.fillWidth: true
                icon.name: "expand"
                text: i18nc("@action:button", "Expand All Subspaces")
                display: QQC2.AbstractButton.IconOnly
                onClicked: bar.account.spaces.setAllExpanded(true)
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            QQC2.ToolButton {
                Layout.fillWidth: true
                icon.name: "collapse"
                text: i18nc("@action:button", "Collapse All Subspaces")
                display: QQC2.AbstractButton.IconOnly
                onClicked: bar.account.spaces.setAllExpanded(false)
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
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
