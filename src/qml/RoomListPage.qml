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

    title: i18nc("@title", "Rooms")
    /** The main view this list sits in: it opens the rooms. */
    required property var mainView
    readonly property string currentRoomId: mainView.currentRoomId
    readonly property alias proxy: roomsProxy
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

    /** A gomuks preference outside any room (re-read when the preferences change). */
    function pref(key) {
        return page.account.preferences.revision >= 0 ? page.account.preferences.get(key) : undefined
    }

    /** The account menu, from the account button over the spaces. */
    function openAccountMenu(source) {
        accountMenu.popup(source, 0, source.height)
    }

    // The account menu: accounts, settings, about.
    QQC2.Menu {
        id: accountMenu
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Switch Account…")
            icon.name: "system-users"
            visible: AccountManager.count > 1
            height: visible ? implicitHeight : 0
            onTriggered: accountsDialog.open()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Add Account…")
            icon.name: "list-add-user"
            onTriggered: applicationWindow().showLogin()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Remove This Account…")
            icon.name: "list-remove-user"
            onTriggered: removeDialog.open()
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "kmuks Settings…")
            icon.name: "configure"
            onTriggered: applicationWindow().showAppSettings()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "gomuks Preferences…")
            icon.name: "view-list-details"
            onTriggered: applicationWindow().showSettings()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Notifications…")
            icon.name: "preferences-desktop-notification"
            onTriggered: applicationWindow().showNotificationRules()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Ignored Users…")
            icon.name: "im-user-ignore"
            onTriggered: applicationWindow().showIgnoredUsers()
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "About kmuks")
            icon.name: "help-about"
            onTriggered: applicationWindow().showAbout()
        }
    }

    Shortcut {
        sequence: "Ctrl+,"
        onActivated: applicationWindow().showSettings()
    }

    padding: 0
    // The rows' line heights: the desktop style's labels are taller than their text.
    FontMetrics {
        id: nameMetrics
        font.family: Kirigami.Theme.defaultFont.family
        font.pointSize: Kirigami.Theme.defaultFont.pointSize
        font.bold: true
    }
    FontMetrics {
        id: previewMetrics
        font: Style.smallFont
    }
    readonly property real nameHeight: Math.ceil(nameMetrics.height)
    readonly property real previewLineHeight: Math.ceil(previewMetrics.lineSpacing)
    // On its panel.
    background: null

    /** Now, a minute at most out of date: what the room list's times are relative to. */
    property date now: new Date()
    Timer {
        interval: 60000
        running: true
        repeat: true
        onTriggered: page.now = new Date()
    }

    /** A room's last activity: the time today, "Yesterday", the weekday this week, else the date. */
    function listTime(ms) {
        if (!ms || ms <= 0) {
            return ""
        }
        const when = new Date(ms)
        const startOfDay = d => new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime()
        const days = Math.round((startOfDay(page.now) - startOfDay(when)) / 86400000)
        if (days <= 0) {
            return Qt.formatTime(when, Qt.locale().timeFormat(Locale.ShortFormat))
        }
        if (days === 1) {
            return i18nc("@info room list time", "Yesterday")
        }
        if (days < 7) {
            return Qt.locale().dayName(when.getDay(), Locale.ShortFormat)
        }
        return Qt.formatDate(when, Qt.locale().dateFormat(Locale.ShortFormat))
    }

    function openRoom(roomId) {
        page.mainView.openRoom(roomId)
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

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Mentions")
            icon.name: "notifications"
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.mainView.openMentions(page.mainView.currentRoomId)
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Search Messages")
            icon.name: "search"
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: "Ctrl+Shift+F"
            onTriggered: page.mainView.openSearch(page.mainView.currentRoomId)
        },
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
            text: i18nc("@action:button", "Explore Public Rooms…")
            icon.name: "find-location"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: applicationWindow().mainView.openSidePanel(Qt.resolvedUrl("RoomDirectoryPage.qml"), { account: page.account })
        }
    ]

    header: ColumnLayout {
        spacing: 0
        PaneHeader {
            Layout.fillWidth: true
            page: page
        }
        ConnectionBanner {
            Layout.fillWidth: true
            account: page.account
        }
        Kirigami.SearchField {
            id: searchField
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.smallSpacing * 2
            Layout.rightMargin: Kirigami.Units.smallSpacing * 2
            Layout.bottomMargin: Kirigami.Units.smallSpacing * 2
            background: Rectangle {
                implicitHeight: Kirigami.Units.gridUnit * 1.9
                radius: Style.rowRadius
                color: Qt.alpha(Kirigami.Theme.textColor, 0.06)
                border.width: searchField.activeFocus ? 1 : 0
                border.color: Kirigami.Theme.focusColor
            }
            onTextChanged: roomsProxy.filterText = text
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        QQC2.ScrollView {
            id: roomScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Clear of the panel's round corners.
            Layout.bottomMargin: Style.rowInset
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff
            Component.onCompleted: Style.slimScrollBar(roomScroll)

            ListView {
                id: list

                RoomListProxy {
                    id: roomsProxy
                    sourceModel: page.account.rooms
                    pinFavorites: page.pref("pin_favorites")
                    pinLowPriority: page.pref("pin_low_priority")
                    alphabetical: page.pref("alphabetical_order")
                }
                // The same rows, but each re-sort announced as rows moving, so they slide into place.
                model: MovingListModel {
                    sourceModel: roomsProxy
                    keyRole: "roomId"
                }

                reuseItems: true

                // A room getting a message slides up to its place; the others make way.
                move: Transition {
                    NumberAnimation {
                        properties: "y"
                        duration: Kirigami.Units.longDuration
                        easing.type: Easing.OutCubic
                    }
                }
                moveDisplaced: Transition {
                    NumberAnimation {
                        properties: "y"
                        duration: Kirigami.Units.longDuration
                        easing.type: Easing.OutCubic
                    }
                }
                add: Transition {
                    NumberAnimation {
                        property: "opacity"
                        from: 0
                        to: 1
                        duration: Kirigami.Units.longDuration
                    }
                }
                addDisplaced: Transition {
                    NumberAnimation {
                        properties: "y"
                        duration: Kirigami.Units.longDuration
                        easing.type: Easing.OutCubic
                    }
                }
                removeDisplaced: Transition {
                    NumberAnimation {
                        properties: "y"
                        duration: Kirigami.Units.longDuration
                        easing.type: Easing.OutCubic
                    }
                }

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
                    required property bool isLowPriority
                    required property bool isFavourite
                    required property bool isMuted
                    required property url bridgeAvatar
                    required property string bridgeName
                    required property double timestamp
                    // gomuks' "No unreads in low priority": mentions and notifications still count.
                    readonly property bool quiet: isLowPriority && page.pref("mute_low_priority")

                    width: ListView.view.width
                    // Every row as tall as one with two lines of preview; shorter ones are centred.
                    height: topPadding + bottomPadding
                            + Math.max(Math.round(Kirigami.Units.iconSizes.medium * AppSettings.avatarScale / 100),
                                       page.nameHeight + 2 + (page.pref("room_list_preview") ? page.previewLineHeight * 2 : 0))
                    topPadding: Kirigami.Units.smallSpacing + 3
                    bottomPadding: topPadding
                    leftPadding: Style.rowInset + Kirigami.Units.largeSpacing
                    rightPadding: leftPadding
                    topInset: 1
                    bottomInset: 1
                    leftInset: Style.rowInset
                    rightInset: Style.rowInset
                    background: RowBackground {
                        control: delegate
                        selected: delegate.roomId === page.currentRoomId
                    }
                    /** Something new to read here, that isn't muted. */
                    readonly property bool unread: (unreadMessages > 0 && !quiet) || unreadNotifications > 0 || markedUnread || isInvite
                    Accessible.selected: roomId === page.currentRoomId
                    Accessible.name: displayName
                    Accessible.description: unreadHighlights > 0 ? i18ncp("@info", "%1 mention", "%1 mentions", unreadHighlights)
                                          : badge.visible && badge.count > 0 ? i18ncp("@info", "%1 unread message", "%1 unread messages", badge.count)
                                          : badge.visible ? i18nc("@info a room marked as unread", "Unread") : ""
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

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        enabled: !delegate.isInvite
                        onTapped: roomMenu.openFor(delegate)
                    }
                    Keys.onMenuPressed: if (!isInvite) roomMenu.openFor(delegate)

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing

                        RoundAvatar {
                            Layout.preferredWidth: Math.round(Kirigami.Units.iconSizes.medium * AppSettings.avatarScale / 100)
                            Layout.preferredHeight: Layout.preferredWidth
                            name: delegate.displayName
                            source: delegate.isInvite && !page.pref("show_invite_avatars") ? "" : delegate.avatar
                            // The bridged network's logo, in the corner.
                            Rectangle {
                                visible: delegate.bridgeAvatar.toString().length > 0
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: -2
                                width: Kirigami.Units.iconSizes.small + 2
                                height: width
                                radius: width / 2
                                color: Kirigami.Theme.backgroundColor
                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    source: parent.visible ? delegate.bridgeAvatar : ""
                                    sourceSize.width: width * Screen.devicePixelRatio
                                    sourceSize.height: height * Screen.devicePixelRatio
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                }
                                QQC2.ToolTip.text: i18nc("@info:tooltip", "Bridged to %1", delegate.bridgeName)
                                QQC2.ToolTip.visible: bridgeHover.hovered
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                HoverHandler {
                                    id: bridgeHover
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: page.nameHeight
                                    text: delegate.displayName
                                    elide: Text.ElideRight
                                    font.weight: delegate.unread ? Font.Bold : Font.Medium
                                    textFormat: Text.PlainText
                                }
                                // When the last message came.
                                QQC2.Label {
                                    visible: text.length > 0
                                    Layout.preferredHeight: page.nameHeight
                                    text: page.listTime(delegate.timestamp)
                                    font: Style.smallFont
                                    color: delegate.unreadNotifications > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                                    opacity: delegate.unreadNotifications > 0 ? 1 : 0.6
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: page.previewLineHeight * (implicitWidth > width ? 2 : 1)
                                    verticalAlignment: Text.AlignTop
                                    visible: delegate.isInvite || page.pref("room_list_preview")
                                    text: delegate.isInvite ? i18n("Invited by %1", delegate.preview)
                                                            : (delegate.previewSender.length > 0 ? delegate.previewSender + ": " : "")
                                                              + delegate.preview.replace(/\s+/g, " ")
                                    elide: Text.ElideRight
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    textFormat: Text.PlainText
                                    opacity: delegate.unread ? 0.9 : 0.6
                                    font: Style.smallFont
                                }
                                Item {
                                    // Keeps the badge right when there's no preview.
                                    Layout.fillWidth: true
                                    visible: !(delegate.isInvite || page.pref("room_list_preview"))
                                }
                                // What is unread: how many messages, or only that there are some
                                // (AppSettings.unreadStyle; a room marked unread has no number).
                                // Red for a mention, the accent for a notification, else grey.
                                Rectangle {
                                    id: badge
                                    readonly property int count: Math.max(delegate.unreadHighlights, delegate.unreadNotifications,
                                                                          delegate.quiet ? 0 : delegate.unreadMessages)
                                    readonly property bool numbered: count > 0 && AppSettings.unreadStyle === "count"
                                    readonly property bool plain: delegate.unreadHighlights === 0 && delegate.unreadNotifications === 0
                                                                  && !delegate.markedUnread
                                    visible: !delegate.isInvite && (count > 0 || delegate.markedUnread)
                                    readonly property real numberHeight: page.previewLineHeight + 2
                                    readonly property real dotSize: Math.round(Kirigami.Units.gridUnit * 0.55)
                                    Layout.preferredHeight: numbered ? numberHeight : dotSize
                                    Layout.preferredWidth: numbered ? Math.max(numberHeight, Math.ceil(badgeLabel.implicitWidth) + Kirigami.Units.smallSpacing * 2) : dotSize
                                    Layout.leftMargin: Kirigami.Units.smallSpacing
                                    radius: height / 2
                                    color: delegate.unreadHighlights > 0 ? Kirigami.Theme.negativeTextColor
                                         : badge.plain ? Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, badge.numbered ? 0.2 : 0.45)
                                         : Kirigami.Theme.highlightColor
                                    QQC2.Label {
                                        id: badgeLabel
                                        anchors.centerIn: parent
                                        visible: badge.numbered
                                        text: badge.count > 999 ? "999+" : badge.count
                                        font: Style.smallFont
                                        color: badge.plain ? Kirigami.Theme.textColor : Kirigami.Theme.highlightedTextColor
                                    }
                                }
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
                id: accountRow
                required property var account
                width: ListView.view.width
                text: account.displayName || account.username
                highlighted: account === AccountManager.activeAccount
                onClicked: {
                    AccountManager.setActiveAccount(account)
                    accountsDialog.close()
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    RoundAvatar {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        name: accountRow.text
                        source: accountRow.account.avatarMxc.length > 0 ? accountRow.account.mediaImageUrl(accountRow.account.avatarMxc) : ""
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: accountRow.text
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: accountRow.account.userId + " · " + accountRow.account.serverUrl
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font: Style.smallFont
                            opacity: 0.7
                        }
                    }
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        visible: accountRow.highlighted
                        source: "checkmark"
                    }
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

    // A room's menu in the list: right click (or the Menu key) on it.
    QQC2.Menu {
        id: roomMenu
        property string roomId
        property string roomName
        property bool unread
        property bool favourite
        property bool lowPriority
        property bool muted
        function openFor(row) {
            roomId = row.roomId
            roomName = row.displayName
            unread = row.unreadMessages > 0 || row.markedUnread
            favourite = row.isFavourite
            lowPriority = row.isLowPriority
            muted = row.isMuted
            popup()
        }
        QQC2.MenuItem {
            text: roomMenu.unread ? i18nc("@action:inmenu", "Mark as Read") : i18nc("@action:inmenu", "Mark as Unread")
            icon.name: roomMenu.unread ? "mail-mark-read" : "mail-mark-unread"
            onTriggered: roomMenu.unread ? page.account.markRoomRead(roomMenu.roomId) : page.account.setMarkedUnread(roomMenu.roomId, true)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Favourite")
            icon.name: "favorite"
            checkable: true
            checked: roomMenu.favourite
            onTriggered: page.account.setRoomTag(roomMenu.roomId, "m.favourite", !roomMenu.favourite)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Low Priority")
            icon.name: "arrow-down"
            checkable: true
            checked: roomMenu.lowPriority
            onTriggered: page.account.setRoomTag(roomMenu.roomId, "m.lowpriority", !roomMenu.lowPriority)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Mute Notifications")
            icon.name: "notifications-disabled"
            checkable: true
            checked: roomMenu.muted
            onTriggered: page.account.setMuted(roomMenu.roomId, !roomMenu.muted)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Leave Room…")
            icon.name: "system-log-out"
            onTriggered: {
                leaveDialog.roomId = roomMenu.roomId
                leaveDialog.roomName = roomMenu.roomName
                leaveDialog.open()
            }
        }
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
                } else {
                    page.mainView.closeRoom(roomId)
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
