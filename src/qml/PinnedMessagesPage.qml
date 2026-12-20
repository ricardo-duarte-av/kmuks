// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * A room's pinned messages, in the side panel. Clicking one shows the messages around it
 * (get_event_context); each has the timeline's menu (reply, react, unpin…).
 */
Kirigami.Page {
    id: page

    required property Account account
    required property string roomId
    /** The room's timeline: its pins, and where replies and jumps go. */
    required property TimelineModel timeline

    /** The message whose surroundings are shown, if any. */
    property string contextEventId: ""

    signal replyRequested(string eventId, string senderName, string text)
    signal mentionRequested(string userId, string displayName)
    signal userRequested(string userId, string displayName, url avatar)
    signal threadRequested(string rootEventId)
    signal jumpRequested(string eventId)

    title: contextEventId.length > 0 ? i18nc("@title", "Around a Pinned Message")
                                     : i18ncp("@title", "%1 Pinned Message", "%1 Pinned Messages", timeline.pinnedEventIds.length)
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }

    actions: [
        Kirigami.Action {
            visible: page.contextEventId.length > 0
            icon.name: "go-previous"
            text: i18nc("@action:button", "Back to Pinned Messages")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.contextEventId = ""
        },
        Kirigami.Action {
            visible: page.contextEventId.length > 0
            icon.name: "go-jump"
            text: i18nc("@action:button", "Show in Timeline")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.jumpRequested(page.contextEventId)
        },
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    EmojiPicker {
        id: reactionPicker
        property string reactTo
        property TimelineModel model
        account: page.account
        roomId: page.roomId
        roomPacks: page.timeline.prefs.show_room_emoji_packs !== false
        onChosen: choice => choice.emoji !== undefined ? model.react(reactTo, choice.emoji) : model.react(reactTo, choice.mxc, choice.shortcode)
    }

    component MessageList: ListView {
        id: messageList
        required property TimelineModel messages
        property string flashEventId: ""
        model: messages
        clip: true
        verticalLayoutDirection: ListView.BottomToTop
        reuseItems: true
        currentIndex: -1
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        function jumpToEvent(eventId) {
            const row = messages.indexOfEvent(eventId)
            if (row >= 0) {
                positionViewAtIndex(row, ListView.Center)
            } else {
                page.contextEventId = eventId
            }
        }

        delegate: MessageDelegate {
            width: ListView.view.width
            account: page.account
            timeline: messageList.messages
            offerContext: page.contextEventId.length === 0
            onContextRequested: eventId => page.contextEventId = eventId
            onReplyRequested: (eventId, senderName, text) => page.replyRequested(eventId, senderName, text)
            onMentionRequested: (userId, displayName) => page.mentionRequested(userId, displayName)
            onUserRequested: (userId, displayName, avatar) => page.userRequested(userId, displayName, avatar)
            onThreadRequested: rootEventId => page.threadRequested(rootEventId)
            onReactionPickerRequested: (eventId, anchor) => {
                reactionPicker.reactTo = eventId
                reactionPicker.model = messageList.messages
                reactionPicker.parent = anchor
                reactionPicker.x = Math.min(0, anchor.width - reactionPicker.width)
                reactionPicker.y = anchor.height
                reactionPicker.open()
            }
        }
    }

    MessageList {
        id: pinnedList
        anchors.fill: parent
        visible: page.contextEventId.length === 0
        messages: TimelineModel {
            id: pins
            account: page.account
            // Without pins, no room: an empty list would be the whole timeline.
            roomId: page.timeline.pinnedEventIds.length > 0 ? page.roomId : ""
            eventIds: page.timeline.pinnedEventIds
        }
        onCountChanged: Qt.callLater(positionViewAtBeginning)

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pinnedList.count === 0
            icon.name: "pin"
            text: page.timeline.pinnedEventIds.length > 0 ? i18nc("@info", "Loading the pinned messages…") : i18nc("@info", "No pinned messages")
        }
    }

    Loader {
        anchors.fill: parent
        active: page.contextEventId.length > 0
        sourceComponent: MessageList {
            id: contextList
            flashEventId: page.contextEventId
            messages: TimelineModel {
                id: around
                account: page.account
                roomId: page.roomId
                contextEventId: page.contextEventId
            }
            // The message itself in the middle, once its surroundings are in.
            onCountChanged: Qt.callLater(() => {
                const row = around.indexOfEvent(page.contextEventId)
                if (row >= 0) {
                    contextList.positionViewAtIndex(row, ListView.Center)
                }
            })

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                visible: contextList.count === 0
                text: around.error.length > 0 ? around.error : i18nc("@info", "Loading the messages around it…")
            }
        }
    }
}
