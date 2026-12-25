// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** One thread, in the side panel: its root, then its messages, and a composer that posts into it. */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string roomId
    required property string rootEventId

    /** The message being replied to inside the thread, if any: { eventId, senderName, text }. */
    property var replyTo: null

    title: i18nc("@title", "Thread")

    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close Thread")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    /** User IDs mentioned through completion. */
    property var mentioned: []

    EmojiPicker {
        id: reactionPicker
        property string reactTo
        allowText: true
        account: page.account
        roomId: page.roomId
        roomPacks: thread.prefs.show_room_emoji_packs !== false
        onChosen: choice => choice.emoji !== undefined ? thread.react(reactTo, choice.emoji) : thread.react(reactTo, choice.mxc, choice.shortcode)
    }

    CompletionModel {
        id: completion
        account: page.account
        roomId: page.roomId
        roomPacks: thread.prefs.show_room_emoji_packs !== false
    }

    CompletionPopup {
        id: completionPopup
        textArea: composer
        model: completion
        onMentioned: userId => page.mentioned = page.mentioned.concat([userId])
    }

    Connections {
        target: thread
        function onCommandReply(html, error) {
            applicationWindow().showPassiveNotification(html, error ? "long" : "short")
        }
    }

    function send() {
        completionPopup.finish()
        const text = composer.text.trim()
        if (text.length === 0) {
            return
        }
        const command = completion.commandFor(text)
        if (command.command) {
            thread.sendCommand(text, command, page.replyTo ? page.replyTo.eventId : "")
        } else {
            thread.sendText(text, page.replyTo ? page.replyTo.eventId : "", page.mentioned)
        }
        page.mentioned = []
        composer.clear()
        page.replyTo = null
        list.scrollToBottom()
    }

    ListView {
        id: list

        model: TimelineModel {
            id: thread
            onButtonPressFailed: error => applicationWindow().showPassiveNotification(i18nc("@info", "The button press was not sent: %1", error))
            account: page.account
            roomId: page.roomId
            threadRootId: page.rootEventId
        }

        ScrollDownButton {
            parent: list
            list: parent
        }

        // Newest at the bottom, as in the room.
        verticalLayoutDirection: ListView.BottomToTop
        reuseItems: true
        cacheBuffer: Kirigami.Units.gridUnit * 30
        currentIndex: -1

        delegate: MessageDelegate {
            width: ListView.view.width
            account: page.account
            timeline: thread
            onReactionPickerRequested: (eventId, anchor) => {
                reactionPicker.reactTo = eventId
                reactionPicker.parent = anchor
                reactionPicker.x = Math.min(0, anchor.width - reactionPicker.width)
                reactionPicker.y = anchor.height
                reactionPicker.open()
            }
            onReplyRequested: (eventId, senderName, text) => {
                page.replyTo = { eventId: eventId, senderName: senderName, text: text }
                composer.forceActiveFocus()
            }
            onMentionRequested: (userId, displayName) => {
                composer.insert(composer.cursorPosition, "[" + displayName.replace(/[\[\]]/g, "") + "](" + page.account.permalink(userId) + ") ")
                page.mentioned = page.mentioned.concat([userId])
                composer.forceActiveFocus()
            }
        }

        property bool stickToBottom: true
        property bool repositioning: false
        readonly property real distanceFromBottom: originY + contentHeight - (contentY + height)
        function scrollToBottom() {
            repositioning = true
            positionViewAtBeginning()
            repositioning = false
            stickToBottom = true
        }
        onContentYChanged: {
            if (!repositioning) {
                stickToBottom = distanceFromBottom < Kirigami.Units.gridUnit
            }
            if (contentHeight > 0 && contentY - originY < height && thread.hasMoreHistory && !thread.loading) {
                thread.loadMore()
            }
        }
        onContentHeightChanged: if (stickToBottom) Qt.callLater(list.scrollToBottom)
        onCountChanged: if (stickToBottom) Qt.callLater(list.scrollToBottom)

        footer: Item {
            // With BottomToTop the footer sits at the top, above the root.
            width: ListView.view.width
            height: thread.loading ? Kirigami.Units.gridUnit * 3 : Kirigami.Units.smallSpacing
            QQC2.BusyIndicator {
                anchors.centerIn: parent
                running: thread.loading
                visible: running
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !thread.loading
            text: thread.error.length > 0 ? thread.error : i18nc("@info", "Loading the thread…")
        }
    }

    footer: ComposerBox {
        // The side panel keeps clear of its corners itself.
        bottomInset: margin - Style.rowInset
        focused: composer.activeFocus
        attached: list.stickToBottom && list.count > 0
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                visible: page.replyTo !== null
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "mail-reply-sender"
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: page.replyTo ? i18nc("@info", "Replying to %1: %2", page.replyTo.senderName, page.replyTo.text) : ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font: Style.smallFont
                }
                QQC2.ToolButton {
                    icon.name: "dialog-cancel"
                    text: i18nc("@action:button", "Cancel Reply")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.replyTo = null
                }
            }

            RowLayout {
                Layout.fillWidth: true
                QQC2.ScrollView {
                    Layout.fillWidth: true
                    Layout.maximumHeight: Kirigami.Units.gridUnit * 8
                    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff
                    QQC2.TextArea {
                        id: composer
                        background: null
                        placeholderText: i18nc("@info:placeholder", "Reply in thread…")
                        wrapMode: TextEdit.Wrap
                        Accessible.name: i18nc("@label", "Thread message")
                        Keys.onPressed: event => {
                            if (completionPopup.handleKey(event)) {
                                return
                            }
                            const ctrlEnter = thread.prefs.ctrl_enter_send === true
                            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier)
                                    && (!ctrlEnter || (event.modifiers & Qt.ControlModifier))) {
                                page.send()
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape && page.replyTo) {
                                page.replyTo = null
                                event.accepted = true
                            }
                        }
                    }
                }
                SendButton {
                    text: i18nc("@action:button", "Send to Thread")
                    enabled: composer.text.trim().length > 0
                    onClicked: page.send()
                }
            }
        }
    }

    // Opened to reply in it: straight to its message box.
    Component.onCompleted: Qt.callLater(() => composer.forceActiveFocus())
}
