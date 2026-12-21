// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * In the side panel: searching messages, or past mentions and notifications; in one room or all.
 * Clicking a result shows the messages around it, with a way into the room.
 */
Kirigami.Page {
    id: page

    required property Account account
    /** EventListModel.Search or EventListModel.Mentions. */
    property int mode: EventListModel.Search
    /** The room open when this was opened, if any: the search can be limited to it. */
    property string roomId: ""
    property bool roomOnly: roomId.length > 0 && mode === EventListModel.Search

    /** A result whose surroundings are shown: { roomId, eventId }. */
    property var context: null

    readonly property bool searching: mode === EventListModel.Search

    title: context ? context.roomName
         : searching ? i18nc("@title", "Search Messages")
         : i18nc("@title", "Mentions")
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }

    actions: [
        Kirigami.Action {
            visible: page.context !== null
            icon.name: "go-previous"
            text: i18nc("@action:button", "Back to the Results")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.context = null
        },
        Kirigami.Action {
            visible: page.context !== null
            icon.name: "go-jump"
            text: i18nc("@action:button", "Show in the Room")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.showInRoom(page.context.roomId, page.context.eventId)
        },
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    Component.onCompleted: if (searching) searchField.forceActiveFocus()

    /** Opens @p roomId in the middle (this panel stays) and goes to @p eventId there. */
    function showInRoom(roomId, eventId) {
        const view = applicationWindow().mainView
        view.openRoom(roomId, true)
        if (view.roomPage && eventId.length > 0) {
            view.roomPage.jumpToEvent(eventId)
        }
        return view.roomPage
    }

    EventListModel {
        id: results
        account: page.account
        mode: page.mode
        query: page.searching ? searchField.committed : ""
        roomId: page.roomOnly || (!page.searching && scopeBox.checked) ? page.roomId : ""
        allNotifications: !page.searching && kindBox.currentIndex === 1
        serverSearch: page.searching && serverBox.checked
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: page.context === null

        ColumnLayout {
            Layout.fillWidth: true
            // Nested layouts fill the height by default: the list below should get it.
            Layout.fillHeight: false
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                visible: page.searching
                // Searches on Return (or after a pause in typing), not on every key.
                property string committed: ""
                autoAccept: false
                onAccepted: committed = text
                delaySearch: true
                onTextChanged: commitTimer.restart()
                Timer {
                    id: commitTimer
                    interval: 600
                    onTriggered: searchField.committed = searchField.text
                }
                Accessible.name: i18nc("@label:textbox", "Search messages")
            }
            QQC2.ComboBox {
                id: kindBox
                Layout.fillWidth: true
                visible: !page.searching
                model: [i18nc("@item:inlistbox", "Mentions and keywords"), i18nc("@item:inlistbox", "All notifications")]
                Accessible.name: i18nc("@label:listbox", "Show")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                QQC2.CheckBox {
                    id: scopeBox
                    visible: page.roomId.length > 0
                    text: i18nc("@option:check", "This room only")
                    checked: page.roomOnly
                    onToggled: page.roomOnly = checked
                }
                QQC2.CheckBox {
                    id: serverBox
                    visible: page.searching
                    text: i18nc("@option:check", "On the server")
                    QQC2.ToolTip.text: i18nc("@info:tooltip", "Ask the homeserver: it finds older messages gomuks hasn't seen, but not ones in encrypted rooms.")
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
        }

        ListView {
            id: resultList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: results
            reuseItems: true
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
            onAtYEndChanged: if (atYEnd && results.hasMore && !results.loading) results.loadMore()

            delegate: QQC2.ItemDelegate {
                id: result
                required property string roomId
                required property string roomName
                required property url roomAvatar
                required property string eventId
                required property string senderName
                required property url senderAvatar
                required property int senderColor
                required property string body
                required property string timeText

                width: ListView.view.width
                onClicked: page.context = { roomId: roomId, eventId: eventId, roomName: roomName }
                Accessible.name: i18nc("@info a search result: sender, room, text", "%1 in %2: %3", senderName, roomName, body)

                /** The text, escaped, with the searched words in bold. */
                function marked(text) {
                    const escaped = text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\n/g, "<br>")
                    const words = page.searching ? searchField.committed.trim().split(/\s+/).filter(w => w.length > 1) : []
                    if (words.length === 0) {
                        return escaped
                    }
                    const pattern = new RegExp("(" + words.map(w => w.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")).join("|") + ")", "gi")
                    return escaped.replace(pattern, "<b>$1</b>")
                }

                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    RoundAvatar {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        name: result.senderName
                        source: result.senderAvatar
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        RowLayout {
                            Layout.fillWidth: true
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: result.senderName
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.bold: true
                                color: ["#e0457b", "#2e86de", "#20bf6b", "#a55eea", "#fa8231",
                                        "#0fb9b1", "#eb3b5a", "#3867d6", "#8854d0", "#f7b731"][result.senderColor]
                            }
                            QQC2.Label {
                                text: result.timeText
                                font: Kirigami.Theme.smallFont
                                opacity: 0.7
                            }
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            visible: !page.roomOnly && !(scopeBox.visible && scopeBox.checked)
                            text: result.roomName
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: result.marked(result.body)
                            textFormat: Text.StyledText
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            elide: Text.ElideRight
                            maximumLineCount: 4
                        }
                    }
                }
            }

            footer: Item {
                width: ListView.view.width
                height: results.loading ? Kirigami.Units.gridUnit * 3 : 0
                QQC2.BusyIndicator {
                    anchors.centerIn: parent
                    running: results.loading
                    visible: running
                }
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                visible: resultList.count === 0 && !results.loading
                icon.name: results.error.length > 0 ? "dialog-error" : page.searching ? "search" : "notifications"
                text: results.error.length > 0 ? results.error
                    : page.searching ? (searchField.committed.trim().length > 0 ? i18nc("@info", "Nothing found") : i18nc("@info", "Type what to look for"))
                    : i18nc("@info", "No mentions")
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: page.context !== null
        sourceComponent: EventContextView {
            account: page.account
            roomId: page.context.roomId
            eventId: page.context.eventId
            onContextRequested: eventId => page.context = { roomId: page.context.roomId, eventId: eventId, roomName: page.context.roomName }
            onReplyRequested: (eventId, senderName, text) => {
                const room = page.showInRoom(page.context.roomId, "")
                if (room) {
                    room.startReply(eventId, senderName, text)
                }
            }
            onMentionRequested: (userId, displayName) => {
                const room = page.showInRoom(page.context.roomId, "")
                if (room) {
                    room.insertMention(userId, displayName)
                }
            }
            onUserRequested: (userId, displayName, avatar) => applicationWindow().mainView.openUser(userId)
            onThreadRequested: rootEventId => {
                const room = page.showInRoom(page.context.roomId, "")
                if (room) {
                    room.openThread(rootEventId)
                }
            }
        }
    }
}
