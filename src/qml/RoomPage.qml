// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string roomId
    /** The pane keyboard shortcuts go to, when rooms are side by side. */
    property bool selected: true
    /** Side by side with other rooms: offers to close this one. */
    property bool closable: false
    signal closeRequested()
    readonly property url avatar: timeline.roomAvatar

    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    // On its panel.
    background: null

    /** The room's own colour: its picture's, or one made from its ID (no picture, or a grey one). */
    readonly property color tint: {
        const dominant = avatarColors.palette.length > 0 ? avatarColors.dominant : null
        return roomAvatar.loaded && dominant && dominant.hsvSaturation > 0.25 && dominant.hsvValue > 0.2 ? dominant : Style.colorFor(page.roomId)
    }
    Kirigami.ImageColors {
        id: avatarColors
        source: roomAvatar.loaded ? roomAvatar : undefined
    }

    /** Shows @p component in this room's side panel (in the column to the right), replacing what was there. */
    function openSidePanel(component, properties) {
        return applicationWindow().mainView.openSidePanelFor(page.roomId, component, properties)
    }

    /** The message being replied to, if any: { eventId, senderName, text }. */
    property var replyTo: null
    /** The message being edited, if any: { eventId, text }. */
    property var editing: null
    /** People mentioned through completion: sent as m.mentions if still in the text. */
    property var mentioned: []

    function focusComposer() {
        composer.forceActiveFocus()
    }

    function insertMention(userId, displayName) {
        const link = "[" + displayName.replace(/[\[\]]/g, "") + "](" + page.account.permalink(userId) + ")"
        composer.insert(composer.cursorPosition, link + " ")
        page.mentioned = page.mentioned.concat([page.account.permalink(userId)])
        composer.forceActiveFocus()
    }

    title: timeline.roomName
    // The timeline scrolls inside; the page keeps the composer fixed below it.
    verticalScrollBarPolicy: QQC2.ScrollBar.AsNeeded
    padding: 0

    function startReply(eventId, senderName, text) {
        page.cancelEdit()
        page.replyTo = { eventId: eventId, senderName: senderName, text: text }
        composer.forceActiveFocus()
    }

    function startEdit(eventId) {
        if (eventId.length === 0) {
            return
        }
        page.replyTo = null
        page.editing = { eventId: eventId, text: timeline.editableText(eventId), draft: composer.text }
        composer.text = page.editing.text
        composer.cursorPosition = composer.length
        composer.forceActiveFocus()
    }

    function cancelEdit() {
        if (page.editing) {
            composer.text = page.editing.draft
            page.editing = null
        }
    }

    /** Previews to send with the message: [{url, raw (as sent), display}]. */
    property var previews: []
    property var loadingPreviews: []
    /** Links in the text that could have a preview and don't yet. */
    property var previewOffers: []

    function updatePreviewOffers() {
        if (timeline.prefs.send_bundled_url_previews === false) {
            page.previewOffers = []
            page.previews = []
            return
        }
        const pattern = /\bhttps?:\/\/[^\s/_*]+(?:\/\S*)?\b/gi
        const urls = []
        for (let match = pattern.exec(composer.text); match !== null; match = pattern.exec(composer.text)) {
            if (!match[0].startsWith("https://matrix.to")) {
                urls.push(match[0])
            }
        }
        page.previews = page.previews.filter(p => urls.includes(p.url))
        page.previewOffers = urls.filter((url, i) => urls.indexOf(url) === i && !page.previews.some(p => p.url === url)).slice(0, 3)
    }

    function loadPreview(url) {
        page.loadingPreviews = page.loadingPreviews.concat([url])
        page.account.urlPreview(url, timeline.encrypted, (raw, display, error) => {
            page.loadingPreviews = page.loadingPreviews.filter(u => u !== url)
            if (error) {
                applicationWindow().showPassiveNotification(i18nc("@info", "No preview of %1: %2", url, error))
                page.previewOffers = page.previewOffers.filter(u => u !== url)
                return
            }
            if (!composer.text.includes(url)) {
                return
            }
            raw.matched_url = url
            page.previews = page.previews.concat([{ url: url, raw: raw, display: display }])
            page.updatePreviewOffers()
        })
    }

    Timer {
        id: previewOfferTimer
        interval: 500
        onTriggered: page.updatePreviewOffers()
    }

    function send() {
        completionPopup.finish()
        const text = composer.text
        if (text.trim().length === 0) {
            return
        }
        if (page.editing) {
            timeline.editMessage(page.editing.eventId, text)
            page.editing = null
            composer.clear()
            typingNotifier.stop()
            return
        }
        // A command gomuks or a bot runs (MSC4391); gomuks' formatting prefixes stay text.
        const command = completion.commandFor(text.trim())
        if (command.command) {
            timeline.sendCommand(text.trim(), command, page.replyTo ? page.replyTo.eventId : "")
            page.mentioned = []
            composer.clear()
            typingNotifier.stop()
            page.replyTo = null
            return
        }
        // m.mentions wants user IDs; the text has them as permalinks.
        const ids = page.mentioned.map(link => decodeURIComponent(link.substring(link.indexOf("#/") + 2)))
        timeline.sendText(text, page.replyTo ? page.replyTo.eventId : "", ids.filter((id, i) => text.indexOf(page.mentioned[i]) >= 0),
                          page.previews.filter(p => text.includes(p.url)).map(p => p.raw))
        page.previews = []
        page.previewOffers = []
        page.mentioned = []
        composer.clear()
        typingNotifier.stop()
        page.replyTo = null
        list.scrollToBottom()
    }

    // Tell the notifier which room is on screen, so it stays quiet about it.
    function updateVisibleRoom() {
        // Hidden too when another account's view is shown (each keeps its own).
        if (page.visible) {
            AccountManager.setVisibleRoom(page.account, page.roomId)
        } else {
            AccountManager.clearVisibleRoom(page.account, page.roomId)
        }
    }
    onVisibleChanged: updateVisibleRoom()
    Component.onDestruction: {
        typingNotifier.stop()
        AccountManager.clearVisibleRoom(page.account, page.roomId)
    }

    function markReadIfVisible() {
        if (Qt.application.state === Qt.ApplicationActive && page.visible && page.isCurrentPage && list.atYEnd) {
            timeline.markRead()
        }
    }

    actions: [
        Kirigami.Action {
            icon.name: "documentinfo"
            text: i18nc("@action:intoolbar", "Room Details")
            displayHint: Kirigami.DisplayHint.IconOnly | Kirigami.DisplayHint.KeepVisible
            onTriggered: {
                const info = page.openSidePanel(roomInfoComponent, { account: page.account, roomId: page.roomId, timeline: timeline })
                info.mentionRequested.connect(page.insertMention)
            }
        },
        Kirigami.Action {
            text: i18nc("@action:inmenu", "Search in This Room…")
            icon.name: "search"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            // Several rooms side by side: only the selected one's, or none would work.
            shortcut: page.selected ? StandardKey.Find : ""
            onTriggered: applicationWindow().mainView.openSearch(page.roomId)
        },
        Kirigami.Action {
            text: i18nc("@action:inmenu", "Pinned Messages…")
            icon.name: "pin"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: page.openPinned()
        },
        Kirigami.Action {
            icon.name: "configure"
            text: i18nc("@action:inmenu", "Room Settings…")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: page.openSidePanel(roomSettingsPageComponent, { account: page.account, roomId: page.roomId })
        },
        Kirigami.Action {
            icon.name: "view-list-details"
            text: i18nc("@action:inmenu", "Preferences…")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: page.openSidePanel(roomPrefsPageComponent, { account: page.account, roomId: page.roomId, roomName: timeline.roomName })
        },
        Kirigami.Action {
            icon.name: "notifications"
            text: i18nc("@action:inmenu", "Notifications")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Default")
                icon.name: currentRoomSettings.notificationLevel === "default" ? "checkmark" : ""
                onTriggered: page.setNotificationLevel("default")
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "All Messages")
                icon.name: currentRoomSettings.notificationLevel === "all" ? "checkmark" : ""
                onTriggered: page.setNotificationLevel("all")
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Mentions and Keywords")
                icon.name: currentRoomSettings.notificationLevel === "mentions" ? "checkmark" : ""
                onTriggered: page.setNotificationLevel("mentions")
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Mute")
                icon.name: currentRoomSettings.notificationLevel === "mute" ? "checkmark" : ""
                onTriggered: page.setNotificationLevel("mute")
            }
        },
        Kirigami.Action {
            icon.name: "list-add-user"
            text: i18nc("@action:inmenu", "Invite…")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            visible: currentRoomSettings.canInvite
            onTriggered: invitePrompt.open()
        },
        Kirigami.Action {
            icon.name: "edit-copy"
            text: i18nc("@action:inmenu", "Copy Room Link")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: {
                linkCopier.text = "https://matrix.to/#/" + encodeURIComponent(currentRoomSettings.canonicalAlias || page.roomId)
                linkCopier.selectAll()
                linkCopier.copy()
                applicationWindow().showPassiveNotification(i18nc("@info", "Link copied"))
            }
        },
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:intoolbar", "Load Older Messages")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: timeline.hasMoreHistory && !timeline.loading
            onTriggered: timeline.loadMore()
        },
        Kirigami.Action {
            separator: true
            displayHint: Kirigami.DisplayHint.AlwaysHide
        },
        Kirigami.Action {
            icon.name: "system-log-out"
            text: i18nc("@action:inmenu", "Leave Room…")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: leavePrompt.open()
        },
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:intoolbar", "Close Pane")
            visible: page.closable
            displayHint: Kirigami.DisplayHint.IconOnly | Kirigami.DisplayHint.KeepVisible
            onTriggered: page.closeRequested()
        }
    ]

    function setNotificationLevel(level) {
        currentRoomSettings.setNotificationLevel(level, error => {
            if (error) {
                applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the notifications: %1", error))
            }
        })
    }

    RoomSettings {
        id: currentRoomSettings
        account: page.account
        roomId: page.roomId
    }

    TextEdit {
        id: linkCopier
        visible: false
    }

    InviteDialog {
        id: invitePrompt
        roomSettings: currentRoomSettings
        roomName: timeline.roomName
    }

    LeaveRoomDialog {
        id: leavePrompt
        account: page.account
        roomSettings: currentRoomSettings
        roomId: page.roomId
        roomName: timeline.roomName
    }

    Component {
        id: roomSettingsPageComponent
        RoomSettingsPage {}
    }

    Component {
        id: roomPrefsPageComponent
        RoomPreferencesPage {}
    }

    header: QQC2.Control {
        // Each by itself: the desktop style sets them one by one.
        topPadding: 0
        leftPadding: 0
        rightPadding: 0
        bottomPadding: 0
        background: Rectangle {
            topLeftRadius: Style.panelRadius
            topRightRadius: Style.panelRadius
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: Qt.alpha(page.tint, 0.16)
                }
                GradientStop {
                    position: 1
                    color: Qt.alpha(page.tint, 0)
                }
            }
        }
        contentItem: ColumnLayout {
            spacing: 0
            PaneHeader {
                Layout.fillWidth: true
                page: page
                subtitle: timeline.topic
                leading: RoundAvatar {
                    id: roomAvatar
                    width: Kirigami.Units.iconSizes.medium
                    height: width
                    name: timeline.roomName
                    source: timeline.roomAvatar
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                type: Kirigami.MessageType.Error
                visible: timeline.error.length > 0
                text: timeline.error
            }

            // The pinned messages: how many, and the latest; clicking lists them all in the side panel.
            QQC2.ItemDelegate {
                id: pinBar
                Layout.fillWidth: true
                Layout.leftMargin: Style.rowInset
                Layout.rightMargin: Style.rowInset
                Layout.bottomMargin: Style.rowInset
                topPadding: Kirigami.Units.smallSpacing
                bottomPadding: Kirigami.Units.smallSpacing
                leftPadding: Kirigami.Units.largeSpacing
                rightPadding: Kirigami.Units.smallSpacing
                topInset: 0
                bottomInset: 0
                leftInset: 0
                rightInset: 0
                background: RowBackground {
                    control: pinBar
                    color: Qt.alpha(Kirigami.Theme.textColor, pinBar.down ? 0.14 : pinBar.hovered ? 0.1 : 0.05)
                }
                visible: timeline.pinnedEventIds.length > 0
                readonly property int count: timeline.pinnedEventIds.length
                readonly property string eventId: count > 0 ? timeline.pinnedEventIds[count - 1] : ""
                readonly property string preview: timeline.fetchRevision >= 0 && eventId.length > 0 ? timeline.messagePreview(eventId) : ""
                onClicked: page.openPinned()
                Accessible.name: i18ncp("@info", "%1 pinned message, latest: %2", "%1 pinned messages, latest: %2", count, preview)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        source: "pin"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: i18ncp("@info", "%1 pinned message", "%1 pinned messages", pinBar.count)
                            font: Style.smallFont
                            color: Kirigami.Theme.highlightColor
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: {
                                const who = timeline.fetchRevision >= 0 ? timeline.messageSender(pinBar.eventId) : ""
                                return (who.length > 0 ? who + ": " : "") + pinBar.preview
                            }
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                    }
                    QQC2.ToolButton {
                        visible: timeline.canPin
                        icon.name: "window-unpin"
                        text: i18nc("@action:button", "Unpin the Latest")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: timeline.setPinned(pinBar.eventId, false)
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                    }
                }
            }
        }
    }

    ListView {
        id: list

        model: TimelineModel {
            id: timeline
            onButtonPressFailed: error => applicationWindow().showPassiveNotification(i18nc("@info", "The button press was not sent: %1", error))
            account: page.account
            roomId: page.roomId
        }

        /** The message briefly highlighted after jumping to it. */
        property string flashEventId: ""
        property string pendingJump: ""
        /** The pending jump moves only as far as needed (see jumpToEvent). */
        property bool jumpGentle: false
        property int jumpPages: 0

        /**
         * Shows @p eventId, loading older messages until it turns up (at most 50 pages); gives
         * up quietly if it isn't in the room's history.
         */
        function jumpToEvent(eventId, gentle) {
            if (eventId.length === 0) {
                return
            }
            if (eventId !== list.pendingJump) {
                list.jumpPages = 0
                list.jumpGentle = !!gentle
            }
            const row = timeline.indexOfEvent(eventId)
            if (row >= 0) {
                list.pendingJump = ""
                if (list.jumpGentle) {
                    // Only as far as needed: a recent message leaves the view at the bottom.
                    list.pendingFollow = false
                    list.positionViewAtIndex(row, ListView.Contain)
                    list.stickToBottom = list.distanceFromBottom < Kirigami.Units.gridUnit
                } else {
                    list.pendingFollow = false
                    list.stickToBottom = false
                    list.positionViewAtIndex(row, ListView.Center)
                }
                list.flashEventId = eventId
                flashTimer.interval = list.jumpGentle ? 4000 : 1500
                flashTimer.restart()
                return
            }
            if (!list.jumpGentle) {
                list.pendingFollow = false
                list.stickToBottom = false
            }
            if (!timeline.hasMoreHistory || list.jumpPages >= 50) {
                list.pendingJump = ""
                applicationWindow().showPassiveNotification(i18nc("@info", "That message could not be found"))
                return
            }
            list.pendingJump = eventId
            ++list.jumpPages
            if (!timeline.loading) {
                timeline.loadMore()
            }
        }

        Timer {
            id: flashTimer
            interval: 1500
            onTriggered: list.flashEventId = ""
        }

        // Jumping to the first unread message: loads older pages until the marker is placed.
        property bool pendingUnread: false
        property int unreadPages: 0
        /** The unread marker is above the view (or not loaded yet). */
        property bool unreadAbove: false
        property bool unreadDismissed: false
        function updateUnreadAbove() {
            if (timeline.unreadCount === 0) {
                unreadAbove = false
                return
            }
            const row = timeline.unreadMarkerRow()
            if (row < 0) {
                unreadAbove = true
                return
            }
            const item = list.itemAtIndex(row)
            // Newest at the bottom: an item not made yet is far above, one made may be just above.
            unreadAbove = !item || item.y + item.height < list.contentY
            if (!unreadAbove) {
                // Seen: no need to offer it any more.
                unreadDismissed = true
            }
        }
        function jumpToUnread() {
            pendingFollow = false
            stickToBottom = false
            const row = timeline.unreadMarkerRow()
            if (row >= 0) {
                pendingUnread = false
                positionViewAtIndex(row, ListView.Center)
                stickToBottom = false
                unreadDismissed = true
                return
            }
            if (!timeline.hasMoreHistory || unreadPages >= 50) {
                pendingUnread = false
                applicationWindow().showPassiveNotification(i18nc("@info", "The first unread message could not be found"))
                return
            }
            pendingUnread = true
            ++unreadPages
            if (!timeline.loading) {
                timeline.loadMore()
            }
        }
        Timer {
            id: unreadCheck
            interval: 100
            onTriggered: list.updateUnreadAbove()
        }

        Connections {
            target: timeline
            function onUnreadMarkerChanged() {
                if (list.pendingUnread) {
                    list.jumpToUnread()
                }
                unreadCheck.restart()
            }
        }

        // The way to the first unread message, over the top of the timeline.
        QQC2.Control {
            parent: list
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: Kirigami.Units.smallSpacing
            z: 2
            visible: timeline.unreadCount > 0 && list.unreadAbove && !list.unreadDismissed
            padding: Kirigami.Units.smallSpacing
            leftPadding: Kirigami.Units.largeSpacing
            background: Rectangle {
                radius: height / 2
                color: Kirigami.Theme.highlightColor
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                QQC2.Label {
                    text: i18ncp("@info", "%1 unread message", "%1 unread messages", timeline.unreadCount)
                    color: Kirigami.Theme.highlightedTextColor
                }
                QQC2.ToolButton {
                    icon.name: "go-up"
                    icon.color: Kirigami.Theme.highlightedTextColor
                    text: i18nc("@action:button", "Jump to First Unread")
                    display: QQC2.AbstractButton.TextBesideIcon
                    Kirigami.Theme.colorSet: Kirigami.Theme.Selection
                    Kirigami.Theme.inherit: false
                    enabled: !list.pendingUnread
                    onClicked: {
                        list.unreadPages = 0
                        list.jumpToUnread()
                    }
                }
                QQC2.ToolButton {
                    icon.name: "dialog-close"
                    icon.color: Kirigami.Theme.highlightedTextColor
                    text: i18nc("@action:button", "Dismiss")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: list.unreadDismissed = true
                }
            }
        }

        Connections {
            target: timeline
            function onLoadingChanged() {
                if (!timeline.loading && list.pendingUnread) {
                    list.jumpToUnread()
                }
                if (!timeline.loading && list.pendingJump.length > 0) {
                    list.jumpToEvent(list.pendingJump, list.jumpGentle)
                }
            }
        }

        ScrollDownButton {
            parent: list
            list: parent
            onClicked: {
                // Nor may a jump still loading older messages.
                list.pendingJump = ""
                list.pendingUnread = false
            }
        }

        // Newest at the bottom; new messages keep the view pinned there.
        verticalLayoutDirection: ListView.BottomToTop
        spacing: 0
        reuseItems: true
        cacheBuffer: Kirigami.Units.gridUnit * 40
        currentIndex: -1

        delegate: MessageDelegate {
            width: ListView.view.width
            account: page.account
            timeline: timeline
            onReplyRequested: (eventId, senderName, text) => page.startReply(eventId, senderName, text)
            onEditRequested: eventId => page.startEdit(eventId)
            onReactionPickerRequested: (eventId, anchor) => page.openPicker(false, anchor, eventId)
            onUserRequested: (userId, displayName, avatar) => page.openUser(userId, displayName, avatar)
            onMentionRequested: (userId, displayName) => page.insertMention(userId, displayName)
            onThreadRequested: rootEventId => page.openSidePanel(threadComponent, {
                account: page.account,
                roomId: page.roomId,
                rootEventId: rootEventId
            })
        }

        // Older messages are above: fetch more when getting close to the top.
        // Follow new messages while the user is at the bottom, also when rows change height (a
        // local echo replaced by the real event, an image that finished loading…). Whether the user
        // is at the bottom is worked out from every scroll, not only from flicks: Kirigami scrolls the
        // wheel by setting contentY, which never ends a "movement".
        property bool stickToBottom: true
        property bool repositioning: false
        readonly property real distanceFromBottom: originY + contentHeight - (contentY + height)

        /**
         * At the bottom when the view or its rows changed size, and to be put back there: until
         * then, the moves Qt makes for the change itself don't count as the user scrolling away.
         */
        property bool pendingFollow: false
        function keepAtBottom() {
            if (stickToBottom || pendingFollow) {
                pendingFollow = true
                Qt.callLater(list.followBottom)
            }
        }

        /** Queued after growth: still at the bottom only if nothing (a jump) moved away meanwhile. */
        function followBottom() {
            const follow = stickToBottom || pendingFollow
            pendingFollow = false
            if (follow) {
                scrollToBottom()
            }
        }

        function scrollToBottom() {
            repositioning = true
            positionViewAtBeginning()
            repositioning = false
            stickToBottom = true
        }

        /** The size last seen: a scroll that comes with a new one is Qt's doing, not the user's. */
        property real seenHeight: 0
        property real seenContentHeight: 0
        onContentYChanged: {
            if (height !== seenHeight || contentHeight !== seenContentHeight) {
                // The view or its rows changed size and Qt moved the content for it, maybe before
                // telling us about the size (the order differs, in a pane say): not a scroll away.
                seenHeight = height
                seenContentHeight = contentHeight
                keepAtBottom()
            } else if (!repositioning && !pendingFollow) {
                stickToBottom = distanceFromBottom < Kirigami.Units.gridUnit
            }
            unreadCheck.restart()
            if (contentHeight > 0 && contentY - originY < height && timeline.hasMoreHistory && !timeline.loading) {
                timeline.loadMore()
            }
        }
        // The window shown again, the composer growing, a banner coming or going…
        onHeightChanged: {
            seenHeight = height
            keepAtBottom()
        }
        // Rows growing above the view (newest at the bottom) leave contentY alone.
        onContentHeightChanged: {
            seenContentHeight = contentHeight
            keepAtBottom()
        }
        onAtYEndChanged: page.markReadIfVisible()
        onCountChanged: {
            keepAtBottom()
            page.markReadIfVisible()
        }

        header: Item {
            // With BottomToTop the header sits at the bottom, under the newest message: who is
            // typing shows there, on a line always kept for it, so nothing moves or is covered.
            width: ListView.view.width
            height: typingLabel.implicitHeight + Kirigami.Units.smallSpacing * 2
            QQC2.Label {
                id: typingLabel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Kirigami.Units.largeSpacing
                anchors.rightMargin: Kirigami.Units.largeSpacing
                text: timeline.typingText.length > 0 ? timeline.typingText : " "
                font: Style.smallFont
                opacity: timeline.typingText.length > 0 ? 0.7 : 0
                elide: Text.ElideRight
                Behavior on opacity {
                    NumberAnimation {
                        duration: Kirigami.Units.shortDuration
                    }
                }
            }
        }

        footer: Item {
            width: ListView.view.width
            height: timeline.loading || !timeline.hasMoreHistory ? Kirigami.Units.gridUnit * 4 : 0
            QQC2.BusyIndicator {
                anchors.centerIn: parent
                visible: timeline.loading
                running: visible
            }
            QQC2.Label {
                anchors.centerIn: parent
                visible: !timeline.loading && !timeline.hasMoreHistory
                text: i18nc("@info", "This is the beginning of the room")
                opacity: 0.6
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !timeline.loading
            icon.name: "dialog-messages"
            text: i18nc("@info", "No messages yet")
        }
    }

    Component {
        id: roomInfoComponent
        RoomInfoPage {}
    }

    Component {
        id: threadComponent
        ThreadPage {}
    }

    Component {
        id: userComponent
        UserPage {}
    }

    // Power levels and roles on a person's page (no member list: that is fetched only to be shown).
    readonly property MemberListModel roomMembers: MemberListModel {
        account: page.account
        roomId: page.roomId
        listMembers: false
    }

    /** Shows a person in the side panel. */
    /** Goes to @p eventId in the timeline (loading older messages as needed). */
    function jumpToEvent(eventId) {
        list.jumpToEvent(eventId)
    }

    /** Shows @p eventId (opened from a notification): highlighted a while, moving only as far as needed. */
    function showEvent(eventId) {
        // Once the page has its size.
        Qt.callLater(list.jumpToEvent, eventId, true)
    }

    function openThread(rootEventId) {
        page.openSidePanel(threadComponent, { account: page.account, roomId: page.roomId, rootEventId: rootEventId })
    }

    function openPinned() {
        const pinned = page.openSidePanel(pinnedComponent, {
            account: page.account,
            roomId: page.roomId,
            timeline: timeline
        })
        pinned.replyRequested.connect(page.startReply)
        pinned.mentionRequested.connect(page.insertMention)
        pinned.userRequested.connect(page.openUser)
        pinned.threadRequested.connect(rootEventId => page.openSidePanel(threadComponent, {
            account: page.account,
            roomId: page.roomId,
            rootEventId: rootEventId
        }))
        pinned.jumpRequested.connect(eventId => list.jumpToEvent(eventId))
    }

    Component {
        id: pinnedComponent
        PinnedMessagesPage {}
    }

    function openUser(userId, displayName, avatar) {
        const user = page.openSidePanel(userComponent, {
            account: page.account,
            userId: userId,
            displayName: displayName,
            avatar: avatar,
            roomId: page.roomId,
            members: page.roomMembers
        })
        user.mentionRequested.connect(page.insertMention)
    }

    // One picker for the composer (emoji, stickers) and for reactions, made when first opened.
    Loader {
        id: pickerLoader
        active: false
        sourceComponent: Component {
            EmojiPicker {
                id: picker
                account: page.account
                roomId: page.roomId
                roomPacks: timeline.prefs.show_room_emoji_packs !== false
                /** The message to react to; empty when picking for the composer. */
                property string reactTo: ""
                allowText: reactTo.length > 0
                onChosen: choice => {
                    if (picker.reactTo.length > 0) {
                        if (choice.emoji !== undefined) {
                            timeline.react(picker.reactTo, choice.emoji)
                        } else {
                            timeline.react(picker.reactTo, choice.mxc, choice.shortcode)
                        }
                    } else if (picker.stickers) {
                        timeline.sendSticker(choice, page.replyTo ? page.replyTo.eventId : "")
                        page.replyTo = null
                        list.scrollToBottom()
                    } else {
                        composer.insert(composer.cursorPosition, choice.emoji !== undefined ? choice.emoji : choice.markdown + " ")
                        composer.forceActiveFocus()
                    }
                }
            }
        }
    }

    /** Opens the picker over @p anchor: for the composer, or to react to @p eventId. */
    function openPicker(stickers, anchor, eventId) {
        pickerLoader.active = true
        const picker = pickerLoader.item
        picker.stickers = stickers
        picker.reactTo = eventId || ""
        picker.parent = anchor
        picker.x = Math.min(0, anchor.width - picker.width)
        picker.y = eventId ? anchor.height : -picker.height - Kirigami.Units.smallSpacing
        picker.open()
    }

    CompletionModel {
        id: completion
        account: page.account
        roomId: page.roomId
        roomPacks: timeline.prefs.show_room_emoji_packs !== false
    }

    CompletionPopup {
        id: completionPopup
        textArea: composer
        model: completion
        onMentioned: userId => page.mentioned = page.mentioned.concat([page.account.permalink(userId)])
    }

    Connections {
        target: timeline
        function onCommandReply(html, error) {
            commandReplyMessage.text = html
            commandReplyMessage.type = error ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            commandReplyMessage.visible = true
        }
    }

    // Typing notifications: renewed while typing, withdrawn when the text is sent or cleared.
    QtObject {
        id: typingNotifier
        property bool active: false
        property double lastSent: 0
        function typing() {
            const now = Date.now()
            if (!active || now - lastSent > 15000) {
                page.account.setTyping(page.roomId, 20000)
                active = true
                lastSent = now
            }
            idleTimer.restart()
        }
        function stop() {
            idleTimer.stop()
            if (active) {
                page.account.setTyping(page.roomId, 0)
                active = false
            }
        }
    }
    Timer {
        id: idleTimer
        interval: 5000
        onTriggered: typingNotifier.stop()
    }

    /** Asks about @p urls (caption, gallery) before sending them. */
    /** Something shared to this room: @p files to the sending dialog, with @p text as their caption;
     * text alone into the composer. */
    function receiveShare(files, text) {
        if (files && files.length > 0) {
            sendDialogLoader.active = true
            sendDialogLoader.item.openWith(files, page.replyTo ? page.replyTo.eventId : "", text || "")
        } else if (text && text.length > 0) {
            composer.insert(composer.cursorPosition, text)
            composer.forceActiveFocus()
        }
    }

    function sendFiles(urls) {
        sendDialogLoader.active = true
        sendDialogLoader.item.openWith(urls, page.replyTo ? page.replyTo.eventId : "")
    }

    VoiceRecorder {
        id: recorder
        onFinished: (file, durationMs, mimeType) => {
            page.account.transfers.sendVoice(page.roomId, file, durationMs, mimeType, page.replyTo ? page.replyTo.eventId : "")
            page.replyTo = null
            list.stickToBottom = true
        }
    }

    Loader {
        id: sendDialogLoader
        active: false
        sourceComponent: Component {
            SendFilesDialog {
                id: sendDialog
                account: page.account
                roomId: page.roomId
                onSent: {
                    page.replyTo = null
                    list.stickToBottom = true
                }
            }
        }
    }

    Loader {
        id: attachDialogLoader
        active: false
        sourceComponent: Component {
            Dialogs.FileDialog {
                id: attachDialog
                fileMode: Dialogs.FileDialog.OpenFiles
                title: i18nc("@title:window", "Send Files")
                onAccepted: page.sendFiles(selectedFiles)
            }
        }
    }

    Connections {
        target: page.account.transfers
        function onFinished(transferId, error) {
            if (error.length > 0) {
                applicationWindow().showPassiveNotification(i18nc("@info", "Could not send the file: %1", error))
            }
        }
    }

    DropArea {
        id: dropArea
        parent: page.contentItem ? page.contentItem : page
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: drop => {
            const files = drop.urls.filter(url => url.toString().startsWith("file:"))
            if (files.length > 0) {
                page.sendFiles(files)
                drop.accept(Qt.CopyAction)
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: dropArea.containsDrag
            color: Kirigami.Theme.highlightColor
            opacity: 0.2
            border.color: Kirigami.Theme.highlightColor
            border.width: 2
        }
    }

    Connections {
        target: Qt.application
        function onStateChanged() {
            page.markReadIfVisible()
        }
    }
    onIsCurrentPageChanged: {
        updateVisibleRoom()
        markReadIfVisible()
    }

    footer: ComposerBox {
        focused: composer.activeFocus
        attached: list.stickToBottom && list.count > 0

        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            // Recording a voice message: how long, and send or throw away.
            RowLayout {
                Layout.fillWidth: true
                visible: recorder.recording || recorder.error.length > 0
                spacing: Kirigami.Units.smallSpacing

                Rectangle {
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    width: Kirigami.Units.gridUnit * 0.6
                    height: width
                    radius: width / 2
                    visible: recorder.recording
                    color: Kirigami.Theme.negativeTextColor
                    SequentialAnimation on opacity {
                        running: recorder.recording
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.3; duration: 600 }
                        NumberAnimation { to: 1; duration: 600 }
                    }
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: recorder.error.length > 0 ? recorder.error
                        : i18nc("@info recording time", "Recording… %1", Math.floor(recorder.durationMs / 60000) + ":"
                                + String(Math.floor(recorder.durationMs / 1000) % 60).padStart(2, "0"))
                    color: recorder.error.length > 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    elide: Text.ElideRight
                }
                QQC2.ToolButton {
                    visible: recorder.recording
                    icon.name: "edit-delete"
                    text: i18nc("@action:button", "Discard")
                    onClicked: recorder.cancel()
                }
                QQC2.ToolButton {
                    visible: recorder.recording
                    icon.name: "document-send"
                    text: i18nc("@action:button", "Send")
                    onClicked: recorder.stop()
                }
            }

            // gomuks' answer to one of its commands.
            Kirigami.InlineMessage {
                id: commandReplyMessage
                Layout.fillWidth: true
                visible: false
                showCloseButton: true
                icon.name: "dialog-scripts"
                onLinkActivated: link => applicationWindow().openLink(link)
            }

            RowLayout {
                Layout.fillWidth: true
                visible: page.account.transfers.uploading
                QQC2.Label {
                    text: i18nc("@info", "Uploading…")
                    font: Style.smallFont
                }
                QQC2.ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: 1
                    value: page.account.transfers.uploadProgress
                }
            }

            // Link previews to send with the message: offered for each link, made when asked.
            Flow {
                Layout.fillWidth: true
                visible: page.previewOffers.length > 0 && !page.editing
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.editing ? [] : page.previewOffers
                    delegate: QQC2.Button {
                        required property string modelData
                        readonly property bool loading: page.loadingPreviews.includes(modelData)
                        flat: true
                        icon.name: loading ? "view-refresh" : "insert-link"
                        enabled: !loading
                        text: loading ? i18nc("@info", "Loading a preview of %1…", modelData)
                                      : i18nc("@action:button", "Preview %1", modelData)
                        width: Math.min(implicitWidth, parent.width)
                        onClicked: page.loadPreview(modelData)
                    }
                }
            }
            Repeater {
                model: page.editing ? [] : page.previews
                delegate: LinkPreview {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                    preview: modelData.display
                    removable: true
                    compact: true
                    onRemoveRequested: page.previews = page.previews.filter(p => p.url !== modelData.url)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: page.editing !== null
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "document-edit"
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: i18nc("@info", "Editing message")
                    font.bold: true
                }
                QQC2.ToolButton {
                    icon.name: "dialog-cancel"
                    text: i18nc("@action:button", "Cancel editing")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.cancelEdit()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: page.replyTo !== null
                spacing: Kirigami.Units.smallSpacing

                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 3
                    color: Kirigami.Theme.highlightColor
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: page.replyTo ? i18nc("@info", "Replying to %1", page.replyTo.senderName) : ""
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: page.replyTo ? page.replyTo.text : ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        opacity: 0.7
                    }
                }
                QQC2.ToolButton {
                    icon.name: "dialog-cancel"
                    text: i18nc("@action:button", "Cancel reply")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.replyTo = null
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                QQC2.ToolButton {
                    id: attachButton
                    icon.name: "list-add"
                    text: i18nc("@action:button", "Attach")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: attachMenu.popup(attachButton, 0, -attachMenu.implicitHeight)
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.Menu {
                        id: attachMenu
                        QQC2.MenuItem {
                            icon.name: "mail-attachment"
                            text: i18nc("@action:inmenu", "Send a File…")
                            enabled: !page.account.transfers.uploading
                            onTriggered: {
                                attachDialogLoader.active = true
                                attachDialogLoader.item.open()
                            }
                        }
                        QQC2.MenuItem {
                            icon.name: "office-chart-bar"
                            text: i18nc("@action:inmenu", "Create a Poll…")
                            onTriggered: {
                                const dialog = pollDialog.createObject(page.QQC2.Overlay.overlay)
                                dialog.closed.connect(dialog.destroy)
                                dialog.open()
                            }
                        }
                    }
                }

                Component {
                    id: pollDialog
                    CreatePollDialog {
                        onAccepted: timeline.sendPoll(question, answers, maxSelections, disclosed)
                    }
                }

                QQC2.ScrollView {
                    Layout.fillWidth: true
                    Layout.maximumHeight: Kirigami.Units.gridUnit * 8
                    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                    QQC2.TextArea {
                        id: composer
                        background: null
                        placeholderText: composer.width < Kirigami.Units.gridUnit * 11 ? i18nc("@info:placeholder short", "Message")
                                       : timeline.encrypted ? i18nc("@info:placeholder", "Send an encrypted message…")
                                                            : i18nc("@info:placeholder", "Send a message…")
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        Accessible.name: i18nc("@label", "Message")

                        Keys.onPressed: event => {
                            if (completionPopup.handleKey(event)) {
                                return
                            }
                            // Pasted files or a copied picture: to the send dialog.
                            if (event.matches(StandardKey.Paste)) {
                                const files = page.account.transfers.clipboardFiles()
                                if (files.length > 0) {
                                    page.sendFiles(files)
                                    event.accepted = true
                                    return
                                }
                            }
                            // gomuks' "Use Ctrl+Enter to send": then Enter alone is a new line.
                            const ctrlEnter = timeline.prefs.ctrl_enter_send === true
                            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                    && !(event.modifiers & Qt.ShiftModifier)
                                    && (!ctrlEnter || (event.modifiers & Qt.ControlModifier))) {
                                page.send()
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape && page.editing) {
                                page.cancelEdit()
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape && page.replyTo) {
                                page.replyTo = null
                                event.accepted = true
                            } else if (event.key === Qt.Key_Up && composer.length === 0 && !page.editing) {
                                // Up in an empty composer edits our last message, as in most chat apps.
                                const last = timeline.lastEditable()
                                if (last.eventId) {
                                    page.startEdit(last.eventId)
                                    event.accepted = true
                                }
                            }
                        }
                        onTextChanged: {
                            if (page.editing) {
                                return
                            }
                            previewOfferTimer.restart()
                            if (length > 0) {
                                typingNotifier.typing()
                            } else {
                                typingNotifier.stop()
                            }
                        }
                    }
                }

                QQC2.ToolButton {
                    visible: recorder.available && composer.text.length === 0 && !page.editing
                    icon.name: "audio-input-microphone"
                    text: i18nc("@action:button", "Record a Voice Message")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: recorder.start()
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                }

                QQC2.ToolButton {
                    id: emojiButton
                    icon.name: "smiley"
                    text: i18nc("@action:button", "Emoji")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.openPicker(false, emojiButton)
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                }

                QQC2.ToolButton {
                    id: stickerButton
                    icon.name: "image-x-generic"
                    text: i18nc("@action:button", "Stickers")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.openPicker(true, stickerButton)
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                }

                SendButton {
                    Layout.alignment: Qt.AlignVCenter
                    enabled: composer.text.trim().length > 0
                    onClicked: page.send()
                }
            }
        }
    }

    Component.onCompleted: {
        Style.slimScrollBar(page.contentItem)
        updateVisibleRoom()
        composer.forceActiveFocus()
    }
}
