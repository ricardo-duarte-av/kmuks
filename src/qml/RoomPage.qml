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

    /** The message being replied to, if any: { eventId, senderName, text }. */
    property var replyTo: null
    /** The message being edited, if any: { eventId, text }. */
    property var editing: null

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
        timeline.sendText(text, page.replyTo ? page.replyTo.eventId : "")
        composer.clear()
        typingNotifier.stop()
        page.replyTo = null
        list.stickToBottom = true
        list.positionViewAtBeginning()
    }

    // Tell the notifier which room is on screen, so it stays quiet about it.
    function updateVisibleRoom() {
        if (page.isCurrentPage || (applicationWindow().pageStack.wideMode && page.visible)) {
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
            icon.name: "view-refresh"
            text: i18nc("@action:intoolbar", "Load Older Messages")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: timeline.hasMoreHistory && !timeline.loading
            onTriggered: timeline.loadMore()
        }
    ]

    header: QQC2.Control {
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

    ListView {
        id: list

        model: TimelineModel {
            id: timeline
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
        }

        // Older messages are above: fetch more when getting close to the top.
        onContentYChanged: {
            if (contentHeight > 0 && contentY - originY < height && timeline.hasMoreHistory && !timeline.loading) {
                timeline.loadMore()
            }
        }
        // Follow new messages while the user is at the bottom, also when rows change height (a
        // local echo replaced by the real event, an image that finished loading…).
        property bool stickToBottom: true
        onMovementEnded: stickToBottom = atYEnd
        onContentHeightChanged: if (stickToBottom) Qt.callLater(list.positionViewAtBeginning)
        onAtYEndChanged: {
            if (atYEnd) {
                stickToBottom = true
            }
            page.markReadIfVisible()
        }
        onCountChanged: {
            if (stickToBottom) {
                Qt.callLater(list.positionViewAtBeginning)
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

                        Keys.onPressed: event => {
                            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                    && !(event.modifiers & Qt.ShiftModifier)) {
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
