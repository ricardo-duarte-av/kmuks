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

    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

    /** Shows @p component in the side panel column to the right, replacing what was there. */
    function openSidePanel(component, properties) {
        return applicationWindow().mainView.openSidePanel(component, properties)
    }

    /** The message being replied to, if any: { eventId, senderName, text }. */
    property var replyTo: null
    /** The message being edited, if any: { eventId, text }. */
    property var editing: null
    /** People mentioned through completion: sent as m.mentions if still in the text. */
    property var mentioned: []

    function insertMention(userId, displayName) {
        const link = "[" + displayName.replace(/[\[\]]/g, "") + "](" + MemberListModel.permalink(userId) + ")"
        const before = composer.text.substring(0, composer.cursorPosition)
        const at = before.lastIndexOf("@")
        if (mentionPopup.visible && at >= 0) {
            composer.remove(at, composer.cursorPosition)
            composer.insert(at, link + " ")
        } else {
            composer.insert(composer.cursorPosition, link + " ")
        }
        page.mentioned = page.mentioned.concat([MemberListModel.permalink(userId)])
        mentionPopup.close()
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

    function send() {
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
        // m.mentions wants user IDs; the text has them as permalinks.
        const ids = page.mentioned.map(link => decodeURIComponent(link.substring(link.indexOf("#/") + 2)))
        timeline.sendText(text, page.replyTo ? page.replyTo.eventId : "", ids.filter((id, i) => text.indexOf(page.mentioned[i]) >= 0))
        page.mentioned = []
        composer.clear()
        typingNotifier.stop()
        page.replyTo = null
        list.scrollToBottom()
    }

    // Tell the notifier which room is on screen, so it stays quiet about it.
    function updateVisibleRoom() {
        if (page.visible) {
            AccountManager.setVisibleRoom(page.account, page.roomId)
        }
    }
    onVisibleChanged: updateVisibleRoom()
    Component.onDestruction: {
        typingNotifier.stop()
        AccountManager.clearVisibleRoom(page.account, page.roomId)
    }

    function markReadIfVisible() {
        if (Qt.application.state === Qt.ApplicationActive && page.isCurrentPage && list.atYEnd) {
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
            icon.name: "view-refresh"
            text: i18nc("@action:intoolbar", "Load Older Messages")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: timeline.hasMoreHistory && !timeline.loading
            onTriggered: timeline.loadMore()
        }
    ]

    header: ColumnLayout {
        spacing: 0
        PaneHeader {
            Layout.fillWidth: true
            page: page
            leading: Components.Avatar {
                width: Kirigami.Units.iconSizes.medium
                height: width
                name: timeline.roomName
                source: timeline.roomAvatar
            }
        }
    QQC2.Control {
        Layout.fillWidth: true
        visible: timeline.topic.length > 0 || timeline.error.length > 0
        padding: 0
        contentItem: ColumnLayout {
            spacing: 0
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                type: Kirigami.MessageType.Error
                visible: timeline.error.length > 0
                text: timeline.error
            }
            QQC2.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.smallSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: timeline.topic.length > 0
                text: timeline.topic
                textFormat: Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
                opacity: 0.7
                font: Kirigami.Theme.smallFont
            }
            Kirigami.Separator {
                Layout.fillWidth: true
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
            onUserRequested: (userId, displayName, avatar) => page.openUser(userId, displayName, avatar)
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
            if (contentHeight > 0 && contentY - originY < height && timeline.hasMoreHistory && !timeline.loading) {
                timeline.loadMore()
            }
        }
        // Rows growing above the view (newest at the bottom) leave contentY alone.
        onContentHeightChanged: {
            if (stickToBottom) {
                Qt.callLater(list.scrollToBottom)
            }
        }
        onAtYEndChanged: page.markReadIfVisible()
        onCountChanged: {
            if (stickToBottom) {
                Qt.callLater(list.scrollToBottom)
            }
            page.markReadIfVisible()
        }

        header: Item {
            // With BottomToTop the header sits at the bottom, under the newest message.
            width: ListView.view.width
            height: Kirigami.Units.smallSpacing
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

    // The room's members, for power levels on a person's page.
    readonly property MemberListModel roomMembers: MemberListModel {
        account: page.account
        roomId: page.roomId
    }

    /** Shows a person in the side panel. */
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

    // @-mention completion: the members matching the word being typed after an @.
    QQC2.Popup {
        id: mentionPopup
        parent: composer
        y: -height - Kirigami.Units.smallSpacing
        width: Math.min(Kirigami.Units.gridUnit * 20, page.width - Kirigami.Units.gridUnit * 2)
        height: Math.min(mentionList.contentHeight, Kirigami.Units.gridUnit * 12) + topPadding + bottomPadding
        padding: Kirigami.Units.smallSpacing
        closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside
        visible: false

        ListView {
            id: mentionList
            anchors.fill: parent
            clip: true
            currentIndex: 0
            model: MemberListModel {
                id: mentionCandidates
                account: page.account
                roomId: page.roomId
            }
            delegate: QQC2.ItemDelegate {
                id: candidate
                required property int index
                required property string userId
                required property string displayName
                required property url avatar
                width: ListView.view.width
                highlighted: ListView.isCurrentItem
                onClicked: page.insertMention(userId, displayName)
                contentItem: RowLayout {
                    Components.Avatar {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        name: candidate.displayName
                        source: candidate.avatar
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: candidate.displayName
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        text: candidate.userId
                        textFormat: Text.PlainText
                        font: Kirigami.Theme.smallFont
                        opacity: 0.6
                    }
                }
            }
        }
    }

    function updateMentionCompletion() {
        const before = composer.text.substring(0, composer.cursorPosition)
        const match = before.match(/(^|\s)@([^\s@]*)$/)
        if (!match) {
            mentionPopup.close()
            return
        }
        mentionCandidates.filterText = match[2]
        mentionList.currentIndex = 0
        if (mentionList.count > 0) {
            mentionPopup.open()
        } else {
            mentionPopup.close()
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

    function sendFiles(urls) {
        for (const url of urls) {
            page.account.transfers.sendFile(page.roomId, url)
        }
        list.stickToBottom = true
    }

    Dialogs.FileDialog {
        id: attachDialog
        fileMode: Dialogs.FileDialog.OpenFiles
        title: i18nc("@title:window", "Send Files")
        onAccepted: page.sendFiles(selectedFiles)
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

    footer: QQC2.Control {
        padding: Kirigami.Units.smallSpacing
        background: Rectangle {
            color: Kirigami.Theme.backgroundColor
            Kirigami.Separator {
                anchors.top: parent.top
                width: parent.width
            }
        }

        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                visible: timeline.typingText.length > 0
                text: timeline.typingText
                font: Kirigami.Theme.smallFont
                opacity: 0.7
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                visible: page.account.transfers.uploading
                QQC2.Label {
                    text: i18nc("@info", "Uploading…")
                    font: Kirigami.Theme.smallFont
                }
                QQC2.ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: 1
                    value: page.account.transfers.uploadProgress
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
                    icon.name: "mail-attachment"
                    text: i18nc("@action:button", "Send a File…")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: !page.account.transfers.uploading
                    onClicked: attachDialog.open()
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                }

                QQC2.ScrollView {
                    Layout.fillWidth: true
                    Layout.maximumHeight: Kirigami.Units.gridUnit * 8

                    QQC2.TextArea {
                        id: composer
                        placeholderText: timeline.encrypted ? i18nc("@info:placeholder", "Send an encrypted message…")
                                                            : i18nc("@info:placeholder", "Send a message…")
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        Accessible.name: i18nc("@label", "Message")

                        onCursorPositionChanged: page.updateMentionCompletion()

                        Keys.onPressed: event => {
                            if (mentionPopup.visible) {
                                if (event.key === Qt.Key_Down) {
                                    mentionList.incrementCurrentIndex()
                                    event.accepted = true
                                    return
                                } else if (event.key === Qt.Key_Up) {
                                    mentionList.decrementCurrentIndex()
                                    event.accepted = true
                                    return
                                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) {
                                    const item = mentionList.currentItem
                                    if (item) {
                                        page.insertMention(item.userId, item.displayName)
                                    }
                                    event.accepted = true
                                    return
                                } else if (event.key === Qt.Key_Escape) {
                                    mentionPopup.close()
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
                            page.updateMentionCompletion()
                            if (page.editing) {
                                return
                            }
                            if (length > 0) {
                                typingNotifier.typing()
                            } else {
                                typingNotifier.stop()
                            }
                        }
                    }
                }

                QQC2.ToolButton {
                    icon.name: "document-send"
                    text: i18nc("@action:button", "Send")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: composer.text.trim().length > 0
                    onClicked: page.send()
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                }
            }
        }
    }

    Component.onCompleted: {
        updateVisibleRoom()
        composer.forceActiveFocus()
    }
}
