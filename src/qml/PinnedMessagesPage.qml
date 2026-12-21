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

    MessageListView {
        id: pinnedList
        anchors.fill: parent
        visible: page.contextEventId.length === 0
        account: page.account
        offerContext: true
        messages: TimelineModel {
            id: pins
            account: page.account
            // Without pins, no room: an empty list would be the whole timeline.
            roomId: page.timeline.pinnedEventIds.length > 0 ? page.roomId : ""
            eventIds: page.timeline.pinnedEventIds
        }
        onCountChanged: Qt.callLater(positionViewAtBeginning)
        onContextRequested: eventId => page.contextEventId = eventId
        onReplyRequested: (eventId, senderName, text) => page.replyRequested(eventId, senderName, text)
        onMentionRequested: (userId, displayName) => page.mentionRequested(userId, displayName)
        onUserRequested: (userId, displayName, avatar) => page.userRequested(userId, displayName, avatar)
        onThreadRequested: rootEventId => page.threadRequested(rootEventId)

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
        sourceComponent: EventContextView {
            account: page.account
            roomId: page.roomId
            eventId: page.contextEventId
            onContextRequested: eventId => page.contextEventId = eventId
            onReplyRequested: (eventId, senderName, text) => page.replyRequested(eventId, senderName, text)
            onMentionRequested: (userId, displayName) => page.mentionRequested(userId, displayName)
            onUserRequested: (userId, displayName, avatar) => page.userRequested(userId, displayName, avatar)
            onThreadRequested: rootEventId => page.threadRequested(rootEventId)
        }
    }
}
