// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * Who can do what in a room (m.room.power_levels): the level each action and event type needs, and
 * the members with a level of their own. Changes are collected and saved together. Nothing can be
 * set above one's own level, and members at or above it can't be changed.
 */
FormCard.FormCardPage {
    id: page

    required property Account account
    required property string roomId

    title: i18nc("@title", "Permissions")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }

    readonly property RoomSettings settings: RoomSettings {
        account: page.account
        roomId: page.roomId
    }
    readonly property int ownLevel: settings.ownPowerLevel
    readonly property bool editable: settings.canSetPowerLevels
    /** The content being edited; saved as a whole. */
    property var draft: ({})
    property bool dirty: false
    property bool saving: false

    function reset() {
        page.draft = JSON.parse(JSON.stringify(page.settings.powerLevels))
        page.dirty = false
    }
    Component.onCompleted: reset()
    Connections {
        target: page.settings
        function onChanged() {
            if (!page.dirty) {
                page.reset()
            }
        }
    }

    /** The level @p path needs now ("users_default", "events.m.room.name", "notifications.room"…). */
    function levelOf(path) {
        const parts = path.split(/\.([^]*)/)
        if (parts[0] === "events" || parts[0] === "notifications" || parts[0] === "users") {
            const map = page.draft[parts[0]] || {}
            if (map[parts[1]] !== undefined) {
                return map[parts[1]]
            }
            if (parts[0] === "events") {
                return page.draft.state_default !== undefined ? page.draft.state_default : 50
            }
            if (parts[0] === "users") {
                return page.draft.users_default || 0
            }
            return 50
        }
        const defaults = { users_default: 0, events_default: 0, state_default: 50, invite: 0, kick: 50, ban: 50, redact: 50 }
        return page.draft[path] !== undefined ? page.draft[path] : defaults[path]
    }
    function setLevel(path, level) {
        const draft = page.draft
        const parts = path.split(/\.([^]*)/)
        if (parts.length > 1 && parts[1].length > 0) {
            draft[parts[0]] = Object.assign({}, draft[parts[0]] || {})
            draft[parts[0]][parts[1]] = level
        } else {
            draft[path] = level
        }
        page.draft = Object.assign({}, draft)
        page.dirty = true
    }
    function removeUser(userId) {
        const users = Object.assign({}, page.draft.users || {})
        delete users[userId]
        page.draft = Object.assign({}, page.draft, { users: users })
        page.dirty = true
    }
    function removeEvent(type) {
        const events = Object.assign({}, page.draft.events || {})
        delete events[type]
        page.draft = Object.assign({}, page.draft, { events: events })
        page.dirty = true
    }
    function roleName(level) {
        if (level >= 150) {
            return i18nc("@item power level", "Creator")
        }
        if (level >= 100) {
            return i18nc("@item power level", "Admin")
        }
        if (level >= 50) {
            return i18nc("@item power level", "Moderator")
        }
        return i18nc("@item power level", "Member")
    }

    readonly property var actionRows: [
        { path: "users_default", text: i18nc("@label", "New members get") },
        { path: "events_default", text: i18nc("@label", "Send messages") },
        { path: "invite", text: i18nc("@label", "Invite people") },
        { path: "kick", text: i18nc("@label", "Remove people") },
        { path: "ban", text: i18nc("@label", "Ban people") },
        { path: "redact", text: i18nc("@label", "Delete others' messages") },
        { path: "notifications.room", text: i18nc("@label", "Notify everyone (@room)") },
        { path: "state_default", text: i18nc("@label", "Change other settings") },
    ]
    readonly property var eventNames: ({
        "m.room.name": i18nc("@label", "Change the name"),
        "m.room.topic": i18nc("@label", "Change the topic"),
        "m.room.avatar": i18nc("@label", "Change the picture"),
        "m.room.canonical_alias": i18nc("@label", "Change the addresses"),
        "m.room.join_rules": i18nc("@label", "Change who can join"),
        "m.room.history_visibility": i18nc("@label", "Change who can read history"),
        "m.room.guest_access": i18nc("@label", "Change guest access"),
        "m.room.encryption": i18nc("@label", "Turn on encryption"),
        "m.room.power_levels": i18nc("@label", "Change permissions"),
        "m.room.server_acl": i18nc("@label", "Change allowed servers"),
        "m.room.tombstone": i18nc("@label", "Upgrade the room"),
        "m.room.pinned_events": i18nc("@label", "Pin messages"),
        "m.space.child": i18nc("@label", "Manage the space's rooms"),
        "m.reaction": i18nc("@label", "React"),
        "m.room.redaction": i18nc("@label", "Delete own messages"),
        "im.vector.modular.widgets": i18nc("@label", "Change widgets"),
    })
    readonly property var eventRows: Object.keys(draft.events || {}).sort().map(type => ({
        path: "events." + type, type: type, text: eventNames[type] || type
    }))
    readonly property var userRows: Object.keys(draft.users || {}).sort((a, b) => (draft.users[b] - draft.users[a]) || a.localeCompare(b))

    /** A level picked from the roles, or typed. */
    component LevelPicker: RowLayout {
        id: picker
        required property int level
        property bool locked: false
        signal picked(int level)
        spacing: Kirigami.Units.smallSpacing
        QQC2.ComboBox {
            id: roleBox
            enabled: page.editable && !picker.locked
            model: [
                { text: i18nc("@item power level", "Member (0)"), level: 0 },
                { text: i18nc("@item power level", "Moderator (50)"), level: 50 },
                { text: i18nc("@item power level", "Admin (100)"), level: 100 },
                { text: i18nc("@item power level", "Custom"), level: -1 },
            ]
            textRole: "text"
            currentIndex: picker.level === 0 ? 0 : picker.level === 50 ? 1 : picker.level === 100 ? 2 : 3
            onActivated: index => {
                const level = model[index].level
                if (level >= 0) {
                    picker.picked(Math.min(level, page.ownLevel))
                }
            }
        }
        QQC2.SpinBox {
            visible: roleBox.currentIndex === 3
            enabled: page.editable && !picker.locked
            from: -100
            to: page.ownLevel
            editable: true
            value: picker.level
            onValueModified: picker.picked(value)
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormTextDelegate {
            text: i18nc("@info", "Your level here: %1 (%2)", page.ownLevel, page.roleName(page.ownLevel))
            description: page.editable ? "" : i18nc("@info", "You can't change the permissions in this room.")
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Actions")
    }
    FormCard.FormCard {
        Repeater {
            model: page.actionRows
            delegate: FormCard.AbstractFormDelegate {
                required property var modelData
                background: null
                contentItem: RowLayout {
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData.text
                        wrapMode: Text.Wrap
                    }
                    LevelPicker {
                        level: page.levelOf(modelData.path)
                        locked: page.levelOf(modelData.path) > page.ownLevel
                        onPicked: level => page.setLevel(modelData.path, level)
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Event types")
    }
    FormCard.FormCard {
        Repeater {
            model: page.eventRows
            delegate: FormCard.AbstractFormDelegate {
                required property var modelData
                background: null
                contentItem: RowLayout {
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: modelData.text
                            wrapMode: Text.Wrap
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            visible: modelData.text !== modelData.type
                            text: modelData.type
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                            elide: Text.ElideRight
                        }
                    }
                    LevelPicker {
                        level: page.levelOf(modelData.path)
                        locked: page.levelOf(modelData.path) > page.ownLevel
                        onPicked: level => page.setLevel(modelData.path, level)
                    }
                    QQC2.ToolButton {
                        icon.name: "list-remove"
                        text: i18nc("@action:button", "Remove")
                        display: QQC2.AbstractButton.IconOnly
                        enabled: page.editable && page.levelOf(modelData.path) <= page.ownLevel
                        onClicked: page.removeEvent(modelData.type)
                        QQC2.ToolTip.text: i18nc("@info:tooltip", "Use the default for settings again")
                        QQC2.ToolTip.visible: hovered
                    }
                }
            }
        }
        FormCard.AbstractFormDelegate {
            visible: page.editable
            background: null
            contentItem: RowLayout {
                QQC2.TextField {
                    id: newEvent
                    Layout.fillWidth: true
                    placeholderText: i18nc("@info:placeholder", "Event type, like m.room.name")
                    onAccepted: addEvent.clicked()
                }
                QQC2.Button {
                    id: addEvent
                    icon.name: "list-add"
                    text: i18nc("@action:button", "Add")
                    enabled: /^[^\s]+$/.test(newEvent.text)
                    onClicked: {
                        page.setLevel("events." + newEvent.text.trim(), page.levelOf("state_default"))
                        newEvent.text = ""
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Members with their own level")
    }
    FormCard.FormCard {
        Repeater {
            model: page.userRows
            delegate: FormCard.AbstractFormDelegate {
                id: userRow
                required property string modelData
                readonly property int level: page.draft.users[modelData]
                readonly property bool locked: modelData !== page.account.userId && level >= page.ownLevel
                background: null
                contentItem: RowLayout {
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: page.settings.memberName(userRow.modelData)
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: userRow.modelData
                            textFormat: Text.PlainText
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                            elide: Text.ElideRight
                        }
                    }
                    LevelPicker {
                        level: userRow.level
                        locked: userRow.locked
                        onPicked: level => page.setLevel("users." + userRow.modelData, level)
                    }
                    QQC2.ToolButton {
                        icon.name: "list-remove"
                        text: i18nc("@action:button", "Remove")
                        display: QQC2.AbstractButton.IconOnly
                        enabled: page.editable && !userRow.locked
                        onClicked: page.removeUser(userRow.modelData)
                        QQC2.ToolTip.text: i18nc("@info:tooltip", "Back to the level new members get")
                        QQC2.ToolTip.visible: hovered
                    }
                }
            }
        }
        FormCard.AbstractFormDelegate {
            visible: page.editable
            background: null
            contentItem: RowLayout {
                QQC2.TextField {
                    id: newUser
                    Layout.fillWidth: true
                    placeholderText: i18nc("@info:placeholder", "@someone:example.org")
                    onAccepted: addUser.clicked()
                }
                QQC2.Button {
                    id: addUser
                    icon.name: "list-add-user"
                    text: i18nc("@action:button", "Add")
                    enabled: /^@[^:\s]+:\S+$/.test(newUser.text.trim())
                    onClicked: {
                        page.setLevel("users." + newUser.text.trim(), Math.min(50, page.ownLevel))
                        newUser.text = ""
                    }
                }
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        visible: page.editable
        FormCard.FormButtonDelegate {
            icon.name: "document-save"
            text: page.saving ? i18nc("@action:button", "Saving…") : i18nc("@action:button", "Save Changes")
            enabled: page.dirty && !page.saving
            onClicked: {
                page.saving = true
                page.settings.setPowerLevels(page.draft, error => {
                    page.saving = false
                    if (error) {
                        applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the permissions: %1", error))
                        return
                    }
                    page.dirty = false
                    applicationWindow().showPassiveNotification(i18nc("@info", "Permissions saved"))
                })
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "edit-undo"
            text: i18nc("@action:button", "Discard Changes")
            enabled: page.dirty && !page.saving
            onClicked: page.reset()
        }
    }

    Item {
        Layout.preferredHeight: Kirigami.Units.gridUnit
    }
}
