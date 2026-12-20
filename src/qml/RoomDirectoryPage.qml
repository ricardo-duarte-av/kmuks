// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/** Public rooms listed by a server (one's own unless another is named), to look through and join. */
Kirigami.ScrollablePage {
    id: page

    required property Account account

    readonly property string ownServer: account.userId.substring(account.userId.indexOf(":") + 1)
    property string server: ownServer
    property var rooms: []
    property string nextBatch: ""
    property bool loading: false
    property string error: ""
    property int total: 0
    property var joining: []
    property int requests: 0

    title: i18nc("@title", "Public Rooms")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]
    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        PaneHeader {
            Layout.fillWidth: true
            page: page
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.smallSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            Kirigami.SearchField {
                id: search
                Layout.fillWidth: true
                placeholderText: i18nc("@info:placeholder", "Search rooms…")
                onAccepted: page.load(false)
                delaySearch: true
            }
            QQC2.ComboBox {
                id: serverBox
                Layout.preferredWidth: Kirigami.Units.gridUnit * 9
                editable: true
                model: [page.ownServer, "matrix.org"].filter((s, i, all) => all.indexOf(s) === i)
                Accessible.name: i18nc("@label:listbox", "Server")
                onAccepted: {
                    page.server = editText.trim() || page.ownServer
                    page.load(false)
                }
                onActivated: {
                    page.server = currentText
                    page.load(false)
                }
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.smallSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            visible: page.error.length > 0
            type: Kirigami.MessageType.Error
            text: page.error
        }
    }

    function load(more) {
        const params = { limit: 30 }
        if (page.server !== page.ownServer) {
            params.server = page.server
        }
        if (search.text.trim().length > 0) {
            params.filter = { generic_search_term: search.text.trim() }
        }
        if (more) {
            params.since = page.nextBatch
        }
        page.loading = true
        const request = ++page.requests
        page.account.exec("get_room_directory", params, false, (error, data) => {
            if (request !== page.requests) {
                return
            }
            page.loading = false
            if (error) {
                page.error = error
                if (!more) {
                    page.rooms = []
                }
                return
            }
            page.error = ""
            page.rooms = (more ? page.rooms : []).concat(data.chunk || [])
            page.nextBatch = data.next_batch || ""
            page.total = data.total_room_count_estimate || 0
        })
    }

    Component.onCompleted: load(false)

    ListView {
        model: page.rooms
        currentIndex: -1
        footer: QQC2.Button {
            visible: page.nextBatch.length > 0
            x: Kirigami.Units.largeSpacing
            text: i18nc("@action:button", "Show More")
            enabled: !page.loading
            onClicked: page.load(true)
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 2
            visible: !page.loading && page.rooms.length === 0 && page.error.length === 0
            icon.name: "find-location"
            text: i18nc("@info", "No public rooms found")
        }
        QQC2.BusyIndicator {
            anchors.centerIn: parent
            visible: page.loading && page.rooms.length === 0
            running: visible
        }
        delegate: QQC2.ItemDelegate {
            id: row
            required property var modelData
            readonly property string roomId: modelData.room_id
            readonly property bool joined: page.account.isJoined(roomId)
            readonly property string name: modelData.name || modelData.canonical_alias || roomId
            width: ListView.view.width
            Accessible.name: name
            onClicked: if (joined) {
                AccountManager.requestRoom(page.account, roomId)
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Components.Avatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    Layout.alignment: Qt.AlignTop
                    name: row.name
                    source: row.modelData.avatar_url ? page.account.mediaImageUrl(row.modelData.avatar_url) : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.bold: true
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: [row.modelData.canonical_alias || "",
                               i18ncp("@info", "%1 member", "%1 members", row.modelData.num_joined_members || 0)].filter(s => s).join(" · ")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: row.modelData.topic || ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font: Kirigami.Theme.smallFont
                    }
                }
                QQC2.Button {
                    Layout.alignment: Qt.AlignTop
                    visible: !row.joined
                    text: page.joining.includes(row.roomId) ? i18nc("@action:button", "Joining…")
                        : row.modelData.join_rule === "knock" ? i18nc("@action:button", "Ask to Join") : i18nc("@action:button", "Join")
                    enabled: !page.joining.includes(row.roomId)
                    onClicked: {
                        page.joining = page.joining.concat([row.roomId])
                        page.account.joinRoomVia(row.modelData.canonical_alias || row.roomId, [page.server], (roomId, error) => {
                            page.joining = page.joining.filter(id => id !== row.roomId)
                            if (error) {
                                applicationWindow().showPassiveNotification(i18nc("@info", "Could not join: %1", error))
                                return
                            }
                            AccountManager.requestRoom(page.account, roomId)
                            page.rooms = page.rooms.slice()
                        })
                    }
                }
            }
        }
    }
}
