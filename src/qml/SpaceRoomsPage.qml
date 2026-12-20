// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/**
 * A space's rooms, joined or not (its hierarchy, from the homeserver): join or open them, and,
 * for those allowed, mark them suggested, take them out, or add rooms one is in.
 */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string spaceId

    property var rooms: []
    property bool loading: false
    property string error: ""
    property string nextBatch: ""
    /** Rooms being joined: their IDs. */
    property var joining: []

    readonly property RoomSettings space: RoomSettings {
        account: page.account
        roomId: page.spaceId
        onChanged: page.updateSuggested()
    }

    title: page.account.roomDisplayName(page.spaceId)
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    actions: [
        // Opened on its own (not over the room's details): closed with the panel.
        Kirigami.Action {
            visible: page.QQC2.StackView.index === 0
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]
    header: ColumnLayout {
        spacing: 0
        PaneHeader {
            Layout.fillWidth: true
            page: page
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: page.error.length > 0
            type: Kirigami.MessageType.Error
            text: page.error
        }
        QQC2.Button {
            Layout.margins: Kirigami.Units.smallSpacing
            visible: page.space.canManageChildren
            icon.name: "list-add"
            text: i18nc("@action:button", "Add a Room You Are In…")
            onClicked: addDialog.open()
        }
    }

    /** The suggested flags as the space's state now says (they change here first). */
    function updateSuggested() {
        const suggested = {}
        for (const child of page.space.children()) {
            suggested[child.roomId] = child.suggested
        }
        page.rooms = page.rooms.map(room => Object.assign({}, room, { suggested: !!suggested[room.room_id] }))
    }

    function load(more) {
        if (page.loading) {
            return
        }
        page.loading = true
        const params = { room_id: page.spaceId, limit: 50, max_depth: 1 }
        if (more) {
            params.from = page.nextBatch
        }
        page.account.exec("get_space_hierarchy", params, false, (error, data) => {
            page.loading = false
            if (error) {
                page.error = error
                return
            }
            page.error = ""
            // The first is the space itself.
            const found = (data.rooms || []).filter(room => room.room_id !== page.spaceId)
            page.rooms = (more ? page.rooms : []).concat(found)
            page.nextBatch = data.next_batch || ""
            page.updateSuggested()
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
            text: i18nc("@info", "No rooms in this space")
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
            readonly property bool isSpace: modelData.room_type === "m.space"
            width: ListView.view.width
            onClicked: if (joined) {
                AccountManager.requestRoom(page.account, roomId)
            }
            Accessible.name: modelData.name || modelData.canonical_alias || roomId

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Components.Avatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    name: row.modelData.name || row.modelData.canonical_alias || "?"
                    source: row.modelData.avatar_url ? page.account.mediaImageUrl(row.modelData.avatar_url) : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: (row.isSpace ? "📁 " : "") + (row.modelData.name || row.modelData.canonical_alias || row.roomId)
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.bold: row.modelData.suggested
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: {
                            const parts = [i18ncp("@info", "%1 member", "%1 members", row.modelData.num_joined_members || 0)]
                            if (row.modelData.suggested) {
                                parts.push(i18nc("@info", "suggested"))
                            }
                            if (row.modelData.topic) {
                                parts.push(row.modelData.topic)
                            }
                            return parts.join(" · ")
                        }
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                }
                QQC2.Button {
                    visible: !row.joined
                    text: page.joining.includes(row.roomId) ? i18nc("@action:button", "Joining…") : i18nc("@action:button", "Join")
                    enabled: !page.joining.includes(row.roomId)
                    onClicked: {
                        page.joining = page.joining.concat([row.roomId])
                        const userId = page.account.userId
                        page.account.joinRoomVia(row.roomId, [userId.substring(userId.indexOf(":") + 1)], (roomId, error) => {
                            page.joining = page.joining.filter(id => id !== row.roomId)
                            if (error) {
                                applicationWindow().showPassiveNotification(i18nc("@info", "Could not join: %1", error))
                            }
                            page.rooms = page.rooms.slice()
                        })
                    }
                }
                QQC2.ToolButton {
                    visible: page.space.canManageChildren
                    icon.name: "overflow-menu"
                    text: i18nc("@action:button", "More")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: childMenu.popup()
                    QQC2.Menu {
                        id: childMenu
                        QQC2.MenuItem {
                            icon.name: "favorite"
                            text: row.modelData.suggested ? i18nc("@action:inmenu", "Don't Suggest") : i18nc("@action:inmenu", "Suggest to Members")
                            onTriggered: page.space.setChildSuggested(row.roomId, !row.modelData.suggested, page.report)
                        }
                        QQC2.MenuItem {
                            icon.name: "list-remove"
                            text: i18nc("@action:inmenu", "Remove from Space")
                            onTriggered: page.space.removeChild(row.roomId, error => {
                                page.report(error)
                                if (!error) {
                                    page.rooms = page.rooms.filter(room => room.room_id !== row.roomId)
                                }
                            })
                        }
                    }
                }
            }
        }
    }

    function report(error) {
        if (error) {
            applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the space: %1", error))
        }
    }

    // Rooms one is in that aren't in the space yet.
    Kirigami.Dialog {
        id: addDialog
        title: i18nc("@title:window", "Add a Room to %1", page.title)
        preferredWidth: Kirigami.Units.gridUnit * 24
        preferredHeight: Kirigami.Units.gridUnit * 26
        standardButtons: Kirigami.Dialog.Close
        onOpened: {
            addFilter.text = ""
            addFilter.forceActiveFocus()
        }

        ColumnLayout {
            Kirigami.SearchField {
                id: addFilter
                Layout.fillWidth: true
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 20
                clip: true
                model: {
                    const inSpace = page.rooms.map(room => room.room_id)
                    const filter = addFilter.text.toLowerCase()
                    return page.account.joinedRooms().filter(room => room.roomId !== page.spaceId && !inSpace.includes(room.roomId)
                        && (filter.length === 0 || room.name.toLowerCase().includes(filter)))
                }
                delegate: QQC2.ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.name
                    icon.source: modelData.avatar
                    onClicked: page.space.addChild(modelData.roomId, error => {
                        page.report(error)
                        if (!error) {
                            addDialog.close()
                            page.load(false)
                        }
                    })
                }
            }
        }
    }
}
