// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Messages of a TimelineModel outside the room's own timeline (pinned ones, the messages around
 * one): the timeline's delegates and menus, with what they ask for passed on.
 */
ListView {
    id: messageList

    required property Account account
    required property TimelineModel messages
    /** Highlighted (the message whose surroundings these are). */
    property string flashEventId: ""
    /** Clicking a message asks for the messages around it. */
    property bool offerContext: false

    signal contextRequested(string eventId)
    signal replyRequested(string eventId, string senderName, string text)
    signal mentionRequested(string userId, string displayName)
    signal userRequested(string userId, string displayName, url avatar)
    signal threadRequested(string rootEventId)

    model: messages
    clip: true
    verticalLayoutDirection: ListView.BottomToTop
    reuseItems: true
    currentIndex: -1
    QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

    /** Reply targets: shown here if loaded, else asked for as context. */
    function jumpToEvent(eventId) {
        const row = messages.indexOfEvent(eventId)
        if (row >= 0) {
            positionViewAtIndex(row, ListView.Center)
        } else {
            messageList.contextRequested(eventId)
        }
    }

    EmojiPicker {
        id: reactionPicker
        property string reactTo
        account: messageList.account
        roomId: messageList.messages.roomId
        roomPacks: messageList.messages.prefs.show_room_emoji_packs !== false
        onChosen: choice => choice.emoji !== undefined ? messageList.messages.react(reactTo, choice.emoji)
                                                        : messageList.messages.react(reactTo, choice.mxc, choice.shortcode)
    }

    delegate: MessageDelegate {
        width: ListView.view.width
        account: messageList.account
        timeline: messageList.messages
        offerContext: messageList.offerContext
        onContextRequested: eventId => messageList.contextRequested(eventId)
        onReplyRequested: (eventId, senderName, text) => messageList.replyRequested(eventId, senderName, text)
        onMentionRequested: (userId, displayName) => messageList.mentionRequested(userId, displayName)
        onUserRequested: (userId, displayName, avatar) => messageList.userRequested(userId, displayName, avatar)
        onThreadRequested: rootEventId => messageList.threadRequested(rootEventId)
        onReactionPickerRequested: (eventId, anchor) => {
            reactionPicker.reactTo = eventId
            reactionPicker.parent = anchor
            reactionPicker.x = Math.min(0, anchor.width - reactionPicker.width)
            reactionPicker.y = anchor.height
            reactionPicker.open()
        }
    }
}
